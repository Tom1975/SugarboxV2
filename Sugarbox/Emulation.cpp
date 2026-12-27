
#include <chrono>
#include <thread>
#include <sstream>
#include <iostream>
#include <fstream>

#include "Emulation.h"
#include "wav.h"

// Wav registered

#define SND_SEEK_SHORT     0
#define SND_SEEK_LONG      1
#define SND_INSERT_DISK    2
#define SND_EJECT_DISK     3
#define SND_MOTOR_ON       4

//////////////////////////////////////////////
/// ctor/dtor
Emulation::Emulation(INotifier* notifier) :
   debug_action_(DBG_NONE),
   notifier_(notifier),
   motherboard_(nullptr), 
   emulator_engine_(nullptr),
   sna_handler_(nullptr),
   running_thread_(false),
   pause_(false),
   nb_opcode_to_run_(0),
   worker_thread_(nullptr),
   sound_mixer_(nullptr),
   autorun_(true),
   emulation_stopped_(false)
{
}

Emulation::~Emulation()
{
   // End emulation
   Stop();
   delete motherboard_;
}

//////////////////////////////////////////////
///

const char* Emulation::GetBaseDirectory()
{
   return current_path_.c_str();
}

//////////////////////////////////////////////
///
IKeyboard* Emulation::GetKeyboardHandler()
{
   return emulator_engine_->GetKeyboardHandler();
}

void RunLoop(Emulation* emulator)
{
   emulator->EmulationLoop();
}

unsigned int Emulation::GetSpeed()
{
   return emulator_engine_->GetSpeedPercent();
}

void Emulation::Init( IDisplay* display, ISoundFactory* sound, IFrontendSound* sound_mixer, const char* current_path, SugarboxInitialisation& init,
   const char* ini_file)
{
   sound_mixer_ = sound_mixer;
   display_ = display;
   current_path_ = current_path;
   emulator_settings_.Init(&config_manager_, sound);
   emulator_settings_.Load(ini_file);

   emulator_engine_ = new EmulatorEngine();
   emulator_engine_->SetLog( &log_);
   emulator_engine_->SetDirectories(this);
   emulator_engine_->SetConfigurationManager(&config_manager_);
   emulator_engine_->Init(display, nullptr);

   emulator_engine_->SetDefaultConfiguration();
   emulator_engine_->SetSettings(emulator_settings_);
   emulator_engine_->SetNotifier(this);

   emulator_engine_->LoadConfiguration("Current", ini_file, &init);
   emulator_engine_->GetMem()->Initialisation();
   // Update computer
   emulator_engine_->Reinit();

   sound_mixer_->AddWav(SND_SEEK_SHORT, seek_short_wav, sizeof(seek_short_wav));
   sound_mixer_->AddWav(SND_SEEK_LONG, seek_long_wav, sizeof(seek_short_wav));
   sound_mixer_->AddWav(SND_INSERT_DISK, insert_wav, sizeof(seek_short_wav));
   sound_mixer_->AddWav(SND_EJECT_DISK, eject_wav, sizeof(seek_short_wav));
   sound_mixer_->AddWav(SND_MOTOR_ON, drive_mo_wav, sizeof(seek_short_wav));

   disassembler_ = new Z80Desassember(emulator_engine_);

   // Start thread
   running_thread_ = true;
   debug_action_ = init._debug_start ? DBG_BREAK : DBG_NONE;
   worker_thread_ = new std::thread(RunLoop, this);

}

void Emulation::Stop()
{
   // Called by the frontend, then by the destructor : the second time, there is nothing to stop
   if (worker_thread_ == nullptr) return;

   emulator_engine_->GetMixer()->StopMixer();
   running_thread_ = false;
   worker_thread_->join();
   delete worker_thread_;
   worker_thread_ = nullptr;
}

void Emulation::EmulationLoop()
{
   Lock();

   emulator_engine_->GetProc()->stop_on_fetch_ = false;
   while (running_thread_)
   {
      if (pause_)
      {
         // Pause : just wait for something to happen
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
      else 
      {
         auto old_action = debug_action_;
         // Debug mode : what can be done : 
         switch (debug_action_)
         {
         case DBG_NONE:
            emulator_engine_->RunFullSpeed();
            break;
         case DBG_STEP:
            // - Step : Execute one command (Step in)
            emulator_engine_->RunDebugMode(1);
            emulator_engine_->SetRun(false);
            stop_reason_ = IDebugerStopped::Step;
            // After step: pc_ already points to the next instruction to execute
            debug_pc_ = emulator_engine_->GetProc()->pc_;
            debug_action_ = DBG_BREAK;
            break;
         case DBG_RUN:
            // - run until next breakpoint
            if (emulator_engine_->RunTimeSlice(false) == 1)
            {
               debug_action_ = DBG_BREAK;

               // Remove temporary step-over breakpoint if active
               if (step_over_bp_active_)
               {
                  emulator_engine_->RemoveBreakpoint(step_over_bp_addr_);
                  step_over_bp_active_ = false;

                  // Restore any permanent BP that was temporarily removed at the CALL
                  // address to prevent a spurious T=4 re-fire (see StepOver()).
                  if (step_over_removed_bp_)
                  {
                     emulator_engine_->AddBreakpoint(step_over_removed_bp_addr_);
                     step_over_removed_bp_ = false;
                  }

                  stop_reason_ = IDebugerStopped::Step;
               }
               else
               {
                  stop_reason_ = IDebugerStopped::InstructionBreakpoint;
               }
               // DebugNew stops at T=4 of M1 (opcode just fetched, pc_=addr+1).
               // GetPC() = pc_-1 = instruction start address, correct for both
               // regular BP and step-over BP.
               debug_pc_ = emulator_engine_->GetProc()->GetPC();

               // Break notification :
               IBreakpointItem* bp = emulator_engine_->GetBreakpointHandler()->GetCurrentBreakpoint();
               if (bp !=nullptr)
               {
                  for (const auto &it : notifier_list_)
                  {
                     // Send : Number of opcodes

                     it->BreakpointEncountered(bp);
                  }
               }
            }
            break;

         case DBG_RUN_FIXED_OP:
            // xx opcodes run : stop now
            emulator_engine_->RunDebugMode(nb_opcode_to_run_);
            stop_reason_ = IDebugerStopped::Step;
            debug_pc_ = emulator_engine_->GetProc()->pc_;
            debug_action_ = DBG_BREAK;

            // Break notification
            for (auto &it : notifier_list_)
            {
               // Send : Number of opcodes
               it->NotifyBreak(0);
            }
            break;

         case DBG_BREAK:
            // - break : Stop emulation until next command
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            break;

         case DBG_SCRIPT:
            // Scripts waiting : they run (CslScript drives the engine itself). Over, the emulation goes back to
            // what it was doing before (running, or stopped in the debugger)
            RunScripts();
            stop_reason_ = IDebugerStopped::Step;
            debug_pc_ = emulator_engine_->GetProc()->pc_;
            debug_action_ = script_resume_action_;
            break;
         }

         if (old_action != debug_action_ && debug_action_ == DBG_BREAK)
         {
            // Notify anyone interested that the code is stopped
            for (auto& it : notifier_dbg_list_)
            {
               it->NotifyStop(stop_reason_);
            }
         }

         // Script to be run ?
         if (WaitingScript() && debug_action_ != DBG_SCRIPT)
         {
            script_resume_action_ = debug_action_;
            debug_action_ = DBG_SCRIPT;
         }
      }

      LetCommandsThrough();
   }
   emulator_engine_->Stop();
   emulation_stopped_ = true;
   Unlock();
}

void Emulation::Lock()
{
   command_mutex_.lock();
   command_owner_ = std::this_thread::get_id();
}

void Emulation::Unlock()
{
   command_owner_ = std::thread::id();
   command_mutex_.unlock();
}

Emulation::CommandLock::CommandLock(Emulation* emulation) :
   emulation_(emulation),
   owned_(emulation->command_owner_ != std::this_thread::get_id())
{
   // The emulation thread runs with the lock held, and calls back here when a script
   // or a notifier asks for a command: it already owns the machine, locking again
   // would deadlock.
   if (owned_)
   {
      ++emulation_->commands_waiting_;
      emulation_->Lock();
      --emulation_->commands_waiting_;
   }
}

Emulation::CommandLock::~CommandLock()
{
   if (owned_)
   {
      emulation_->Unlock();
   }
}


void Emulation::LetCommandsThrough()
{
   // Commands waiting ? Let all of them through before going on: std::mutex is not
   // fair, relocking straight away could starve them.
   if (commands_waiting_ > 0)
   {
      Unlock();
      while (commands_waiting_ > 0)
      {
         std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
      Lock();
   }
}

bool Emulation::WaitingScript()
{
   std::lock_guard<std::mutex> guard(scripts_mutex_);
   return !scripts_.empty();
}

void Emulation::RunScripts()
{
   for (;;)
   {
      std::filesystem::path script;
      {
         std::lock_guard<std::mutex> guard(scripts_mutex_);
         if (scripts_.empty()) return;
         script = scripts_.front();
         scripts_.pop();
      }
      // At full speed, nothing holds the engine back (sound buffer, VSYNC of the display) : the speed setting of the
      // user comes back after the script
      const bool full_speed = script_full_speed_;
      const EmulatorEngine::SpeedLimit speed_limit = emulator_engine_->GetSpeedLimit();
      if (full_speed) emulator_engine_->SetSpeedLimit(EmulatorEngine::E_FULL);

      CslHost host(this);
      CslScript csl(emulator_engine_, &host);
      csl.RunFile(script);   // an error goes to the log of the host
      if (full_speed) emulator_engine_->SetSpeedLimit(speed_limit);
      if (!running_thread_) return;
   }
}

void Emulation::CslHost::RequestScreenshot(const std::filesystem::path& path)
{
   // The frontend saves a PNG : the name gets its extension
   std::filesystem::path file = path;
   if (!file.has_extension()) file += ".png";
   if (emulation_->display_ != nullptr) emulation_->display_->Screenshot(file.string().c_str());
}

void Emulation::CslHost::Log(const std::string& line)
{
   std::cout << "CSL : " << line << std::endl;
}

bool Emulation::CslHost::OnSlice(uint64_t emulated_us)
{
   // Paced as a slice of the emulation, by the speed setting (E_FULL while a script runs at full speed)
   emulation_->emulator_engine_->HandleSyncro(static_cast<int>(emulated_us * 4));
   // The user interface and the debug server keep working ; a pause holds the script
   emulation_->LetCommandsThrough();
   while (emulation_->pause_ && emulation_->running_thread_)
   {
      std::this_thread::sleep_for(std::chrono::milliseconds(1));
      emulation_->LetCommandsThrough();
   }
   // The application closes : the script stops
   return emulation_->running_thread_;
}

void Emulation::Pause()
{
   pause_ = !pause_;
}

bool Emulation::EmulationRun()
{
   return pause_==false;
}

void Emulation::ChangeConfig(MachineSettings* settings)
{
   const CommandLock lock(this);
   emulator_engine_->ChangeSettings(settings);
   emulator_engine_->OnOff();
   RestartSound();
}

void Emulation::HardReset()
{
   const CommandLock lock(this);
   emulator_engine_->OnOff();
   RestartSound();
}

// Power on also restarts the sound output : the mixer thread is stopped, then started again,
// which reinitialises the audio driver (a stalled stream or a full queue is dropped).
void Emulation::RestartSound()
{
   emulator_engine_->GetMixer()->StopMixer();
   emulator_engine_->GetMixer()->StartMixer();
}

DataContainer* Emulation::CanLoad(const char* file, std::vector<MediaManager::MediaType>list_of_types)
{
   const CommandLock lock(this);
   return emulator_engine_->CanLoad(file, list_of_types);
}

bool Emulation::LoadSnr(const char* path_file)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadSnr(path_file);
}

bool Emulation::LoadBin(const char* path_file)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadBin(path_file);
}

bool Emulation::LoadSnapshot(const char* file_path)
{
   bool ok;
   bool stopped;
   {
      const CommandLock lock(this);
      // Use LoadSnapshotNow() — loads immediately under the mutex.
      // The deferred mechanism (LoadSnapshot → sna_to_load_ flag → HandleSnapshots)
      // never fires in DBG_BREAK state because HandleSnapshots() is only called from
      // RunFullSpeed / RunTimeSlice, so the snapshot would never actually load.
      ok = emulator_engine_->LoadSnapshotNow(file_path);

      stopped = ok && debug_action_ == DBG_BREAK;
      if (stopped)
      {
         stop_reason_ = IDebugerStopped::Pause;
         debug_pc_ = emulator_engine_->GetProc()->pc_;
      }
   }

   // Loaded while stopped in the debugger : the emulation loop sees no transition to DBG_BREAK, so
   // the debug UI (DebugDialog, MemoryDialog, etc.) is told here to refresh. While running, nothing
   // has stopped : a notification would open the debugger, or tell a debug client it is paused.
   if (stopped)
   {
      for (auto& it : notifier_dbg_list_)
         it->NotifyStop(stop_reason_);
   }

   return ok;
}

void Emulation::SaveSnapshot(const char* file_path)
{
   const CommandLock lock(this);
   emulator_engine_->SaveSnapshot(file_path);
}

bool Emulation::SaveSnapshotNow(const char* file_path)
{
   const CommandLock lock(this);
   std::vector<unsigned char> snapshot;
   if (!emulator_engine_->SaveSnapshotNow(snapshot)) return false;
   std::ofstream file(file_path, std::ios::binary);
   file.write(reinterpret_cast<const char*>(snapshot.data()), static_cast<std::streamsize>(snapshot.size()));
   return file.good();
}

void Emulation::RecordSnr(const char* file_path)
{
   const CommandLock lock(this);
   emulator_engine_->StartRecord(file_path);
}

void Emulation::QuickLoadsnapshot()
{
   const CommandLock lock(this);
   emulator_engine_->QuickLoadsnapshot();

}

void Emulation::QuickSavesnapshot()
{
   const CommandLock lock(this);
   emulator_engine_->QuickSavesnapshot();

}


bool Emulation::IsDiskPresent(unsigned int drive)
{
   const CommandLock lock(this);
   return emulator_engine_->IsDiskPresent(drive);
}

void Emulation::InsertBlankDisk(int drive, IDisk::DiskType type)
{
   const CommandLock lock(this);
   emulator_engine_->InsertBlankDisk(drive, type );
}

void Emulation::SaveDiskAs(unsigned int drive_number, const char* file, const FormatType* format_type)
{
   const CommandLock lock(this);
   emulator_engine_->SaveDiskAs(drive_number, file, format_type);
}

int Emulation::LoadDisk(DataContainer* container, unsigned int drive_number , bool differential_load )
{
   const CommandLock lock(this);
   return emulator_engine_->LoadDisk(container, drive_number, differential_load);
}

int Emulation::LoadDisk(const char* container, unsigned int drive_number, bool differential_load)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadDisk(container, drive_number, differential_load);
}

void Emulation::SaveTapeAs(const char* file, TapeFormat tape_format)
{
   const CommandLock lock(this);

   CTape* tape = emulator_engine_->GetTape();
   if (tape != nullptr)
   {
      switch (tape_format)
      {
      case TAPE_WAV:
         tape->SaveAsWav(file);
         break;
      case TAPE_CDT_DRB:
         tape->SaveAsCdtDrb(file);
         break;
      case TAPE_CDT_CSW:
         tape->SaveAsCdtCSW(file);
         break;
      case TAPE_CSW11:
         tape->SaveAsCSW(file, 1, 1);
         break;
      case TAPE_CSW20:
         tape->SaveAsCSW(file, 2, 2);
         break;
      }
   }
}


int Emulation::LoadTape(const char* file_path)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadTape(file_path);
}

int Emulation::LoadTape(IContainedElement* container)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadTape(container);
}

int Emulation::LoadCpr(const char* file_path)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadCpr(file_path);
}

int Emulation::LoadXpr(const char* file_path)
{
   const CommandLock lock(this);
   return emulator_engine_->LoadXpr(file_path);
}

void Emulation::TapeRecord()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->Record();
}

void Emulation::TapePlay()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->Play();
}

void Emulation::TapeFastForward()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->FastForward();
}

void Emulation::TapeRewind()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->Rewind();
}

void Emulation::TapePause()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->Pause();
}

void Emulation::TapeStop()
{
   const CommandLock lock(this);
   return emulator_engine_->GetTape()->StopEject();
}

bool Emulation::IsAutoloadEnabled()
{
   return autorun_;
}

void Emulation::ToggleAutoload()
{
   autorun_ = !autorun_;
}

void Emulation::SetNextRun(const std::string& name)
{
   const CommandLock lock(this);
   next_run_ = name;
}

void Emulation::AutoType(const char* clipboard)
{
   // todo
   emulator_engine_->Paste(clipboard);
}

void Emulation::ItemLoaded(const char* disk_path, int load_ok, int drive_number)
{
   // Register path (for tooltip display)

   // Play insert disk soiund
   sound_mixer_->PlayWav(SND_INSERT_DISK);

   // Suppervisor should be advised of it
   notifier_->DiskLoaded();
   notifier_->DiskInserted(drive_number);

   // A file chosen to be run (SetNextRun)
   if (!next_run_.empty() && drive_number != -1)
   {
      if (load_ok == 0)
      {
         const std::string command = "RUN\"" + next_run_;
         emulator_engine_->Paste(command.c_str());
         emulator_engine_->Paste("\r");
      }
      next_run_.clear();
   }
   // Autoload ?
   // todo : skip startup disk inserted ?
   else if (autorun_ && load_ok == 0 && drive_number != -1)
   {
      char fileToLoad[16] = { 0 };
      switch (emulator_engine_->GetFDC()->GetAutorun(drive_number, fileToLoad, 16))
      {
      case IDisk::AUTO_CPM:
      {
         emulator_engine_->Paste("|CPM");
         emulator_engine_->Paste("\r");
         break;
      }
      case IDisk::AUTO_FILE:
      {
         char wcsCmdLine[256];
         std::snprintf(wcsCmdLine, sizeof(wcsCmdLine), "RUN\"%s", fileToLoad);
         emulator_engine_->Paste(wcsCmdLine);
         emulator_engine_->Paste("\r");
      }
      break;

      default:
         break;
      };
   }
}

void Emulation::DiskEject()
{
   // Play "disk ejection" sound
   sound_mixer_->PlayWav(SND_EJECT_DISK);
   notifier_->DiskEjected();
}

void Emulation::DiskRunning(bool on)
{
   sound_mixer_->PlayWav(SND_MOTOR_ON);
}

void Emulation::TrackChanged(int nb_tracks)
{
   // play the "insert disk" wave
   if (nb_tracks < 20)
      sound_mixer_->PlayWav(SND_SEEK_SHORT);
   else
      sound_mixer_->PlayWav(SND_SEEK_LONG);
      
}

void Emulation::Break()
{
   const CommandLock lock(this);
   const bool was_stopped = (debug_action_ == DBG_BREAK);
   stop_reason_ = IDebugerStopped::Pause;
   debug_pc_ = emulator_engine_->GetProc()->pc_;
   debug_action_ = DBG_BREAK;
   emulator_engine_->SetRun(false);

   // The loop only notifies a stop that happens during one of its slices; this one
   // happens between two of them.
   if (!was_stopped)
   {
      for (auto& it : notifier_dbg_list_)
      {
         it->NotifyStop(stop_reason_);
      }
   }
}

std::vector<std::string> Emulation::GetZ80Registers()
{
   std::vector<std::string> reg_list;
   Z80 * z80 = emulator_engine_->GetProc();

   char reg_buffer[24];

   std::snprintf(reg_buffer, sizeof(reg_buffer), "PC=%4.4Xh", z80->GetPC());
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "SP=%4.4Xh", z80->sp_);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "AF=%4.4Xh", z80->af_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "BC=%4.4Xh", z80->bc_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "HL=%4.4Xh", z80->hl_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "DE=%4.4Xh", z80->de_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "IX=%4.4Xh", z80->ix_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "IY=%4.4Xh", z80->iy_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "AF'=%4.4Xh", z80->af_p_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "BC'=%4.4Xh", z80->bc_p_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "HL'=%4.4Xh", z80->hl_p_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "DE'=%4.4Xh", z80->de_p_.w);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "I=%2.2Xhh", z80->ir_.b.h);
   reg_list.push_back(reg_buffer);
   std::snprintf(reg_buffer, sizeof(reg_buffer), "R=%2.2Xhh", z80->ir_.b.l);
   reg_list.push_back(reg_buffer);

   std::snprintf(reg_buffer, sizeof(reg_buffer), "F=%c%c%c%c%c%c%c%c",
      (z80->af_.b.l&SF) ? 'S' : '-',
      (z80->af_.b.l&ZF) ? 'Z' : '-',
      (z80->af_.b.l&YF) ? '5' : '-',
      (z80->af_.b.l&HF) ? 'H' : '-',
      (z80->af_.b.l&XF) ? '3' : '-',
      (z80->af_.b.l&PF) ? 'P' : '-',
      (z80->af_.b.l&NF) ? 'N' : '-',
      (z80->af_.b.l&CF) ? 'C' : '-'
   ) ;
   reg_list.push_back(reg_buffer);

   std::snprintf(reg_buffer, sizeof(reg_buffer), "F'=%c%c%c%c%c%c%c%c",
      (z80->af_p_.b.l&SF) ? 'S' : '-',
      (z80->af_p_.b.l&ZF) ? 'Z' : '-',
      (z80->af_p_.b.l&YF) ? '5' : '-',
      (z80->af_p_.b.l&HF) ? 'H' : '-',
      (z80->af_p_.b.l&XF) ? '3' : '-',
      (z80->af_p_.b.l&PF) ? 'P' : '-',
      (z80->af_p_.b.l&NF) ? 'N' : '-',
      (z80->af_p_.b.l&CF) ? 'C' : '-'
   );
   reg_list.push_back(reg_buffer);

   std::snprintf(reg_buffer, sizeof(reg_buffer), "MEMPTR=%4.4Xh", z80->mem_ptr_.w);
   reg_list.push_back(reg_buffer);

   std::snprintf(reg_buffer, sizeof(reg_buffer), "IM=%d", z80->interrupt_mode_);
   reg_list.push_back(reg_buffer);
   
   std::snprintf(reg_buffer, sizeof(reg_buffer), "IFF=%c%c", z80->iff1_?'1':'-', z80->iff2_ ? '2' : '-');
   reg_list.push_back(reg_buffer);
   
   std::snprintf(reg_buffer, sizeof(reg_buffer), "Q=%2.2X", z80->q_);
   reg_list.push_back(reg_buffer);

   return reg_list;
}
unsigned int Emulation::ReadMemory( unsigned short address, unsigned char * buffer, unsigned int size)
{
   const CommandLock lock(this);
   emulator_engine_->GetMem()->GetDebugValue(buffer, address, size, Memory::MEM_READ, 0);
   return size;
}

void Emulation::ClearBreakpoints()
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->ClearBreakpoints();
}

void Emulation::CreateBreakpoint(int indice, std::vector<std::string> param)
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->CreateBreakpoint(indice, param);

}

void Emulation::EnableBreakpoint(int bp_number)
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->EnableBreakpoint(bp_number);
}

void Emulation::EnableBreakpoints()
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->EnableBreakpoints();
}

void Emulation::DisableBreakpoint(int bp_number)
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->DisableBreakpoint(bp_number);
}

void Emulation::DisableBreakpoints()
{
   const CommandLock lock(this);
   emulator_engine_->GetBreakpointHandler()->DisableBreakpoints();
}

const char* Emulation::GetStackType(unsigned int index)
{
   // depend on the type of call. TBD !
   // can be : 'call' or 'rst', or 'interrupt'
   return "pushed";
}

unsigned short Emulation::GetStackShort(unsigned int index)
{
   const CommandLock lock(this);
   // address : 
   unsigned short stack_address = emulator_engine_->GetProc()->sp_ + index * 2;
   return emulator_engine_->GetMem()->GetWord(stack_address);
}

int Emulation::Disassemble(unsigned short address, char* buffer, int buffer_size)
{
   char mnemonic[16];
   char argument[16];
   int size_disassembled = disassembler_->DasmMnemonic(address, mnemonic, argument);

   std::snprintf(buffer, buffer_size, "%s %s", mnemonic, argument);
   return size_disassembled;
}

void Emulation::AddNotifier(IBeakpointNotifier* notifier)
{
   notifier_list_.push_back(notifier);
}

void Emulation::RemoveNotifier(IBeakpointNotifier* notifier)
{
   notifier_list_.remove(notifier);
}

void Emulation::AddNotifierDbg(IDebugerStopped* notifier)
{
   notifier_dbg_list_.push_back(notifier);
}

void Emulation::RemoveNotifierDbg(IDebugerStopped* notifier)
{
   notifier_dbg_list_.remove(notifier);
}

void Emulation::Step()
{
   const CommandLock lock(this);
   emulator_engine_->SetStepIn(true);
   emulator_engine_->SetRun(true);
   debug_action_ = DBG_STEP;
}

void Emulation::StepOver()
{
   const CommandLock lock(this);
   Z80* z80 = emulator_engine_->GetProc();
   // After a BP fires (DebugNew T=4), z80->pc_ = instruction+1 (opcode already fetched).
   // Use debug_pc_ which holds the correct instruction start address.
   uint16_t pc = debug_pc_;

   unsigned char opcode[2] = { 0, 0 };
   emulator_engine_->GetMem()->GetDebugValue(opcode, pc, 2, Memory::MEM_READ);

   const unsigned char op = opcode[0];
   uint16_t next_pc = 0;
   bool step_over = false;

   // CALL nn / CALL cc,nn (all 3-byte variants)
   if (op == 0xCD ||
       op == 0xC4 || op == 0xCC ||
       op == 0xD4 || op == 0xDC ||
       op == 0xE4 || op == 0xEC ||
       op == 0xF4 || op == 0xFC)
   {
      next_pc = pc + 3;
      step_over = true;
   }
   // RST n : 0xC7/CF/D7/DF/E7/EF/F7/FF (1 byte)
   else if ((op & 0xC7) == 0xC7)
   {
      next_pc = pc + 1;
      step_over = true;
   }
   // DJNZ (2 bytes)
   else if (op == 0x10)
   {
      next_pc = pc + 2;
      step_over = true;
   }
   // Block instructions : ED B0/B1/B2/B3/B8/B9/BA/BB (LDIR/LDDR/CPIR/CPDR/INIR/INDR/OTIR/OTDR)
   else if (op == 0xED && (opcode[1] & 0xF4) == 0xB0)
   {
      next_pc = pc + 2;
      step_over = true;
   }

   if (step_over)
   {
      // When Z80 is at t_==1 (new_instruction_ state from DBG_STEP), DebugNew will
      // call Tick_Fetch_1 for the CALL, set t_=4, then fire the T=4 BP check.
      // A permanent user BP at the CALL address would match and produce a spurious
      // extra stop. Temporarily remove it; it is restored when step-over ends.
      if (z80->t_ == 1 && emulator_engine_->HasBreakpoint(pc))
      {
         emulator_engine_->RemoveBreakpoint(pc);
         step_over_removed_bp_      = true;
         step_over_removed_bp_addr_ = pc;
      }

      // Set a temporary breakpoint at the instruction after the call/block.
      // It will be removed in EmulationLoop once DBG_RUN stops.
      emulator_engine_->AddBreakpoint(next_pc);
      step_over_bp_active_ = true;
      step_over_bp_addr_   = next_pc;
      debug_action_ = DBG_RUN;
   }
   else
   {
      debug_action_ = DBG_STEP;
   }
}

void Emulation::StepOut()
{
   const CommandLock lock(this);
   Z80* z80 = emulator_engine_->GetProc();
   uint16_t sp = z80->sp_;

   // Read the return address from the top of the stack
   unsigned char ret_bytes[2] = { 0, 0 };
   emulator_engine_->GetMem()->GetDebugValue(ret_bytes, sp,     1, Memory::MEM_READ);
   emulator_engine_->GetMem()->GetDebugValue(ret_bytes + 1, sp + 1, 1, Memory::MEM_READ);
   uint16_t ret_addr = ret_bytes[0] | (static_cast<uint16_t>(ret_bytes[1]) << 8);

   emulator_engine_->SetStepIn(false);  // clear stale step_in_ flag (e.g. from previous stepIn)
   emulator_engine_->AddBreakpoint(ret_addr);
   step_over_bp_active_ = true;
   step_over_bp_addr_   = ret_addr;
   debug_action_ = DBG_RUN;
}

bool Emulation::IsRunning()
{
   return emulator_engine_->IsRunning();
}

bool Emulation::IsStepping()
{
   return debug_action_ != DBG_BREAK;
}

bool Emulation::GetDebugState(unsigned short& pc)
{
   // The emulation thread stops and sets debug_pc_ within one slice, with the lock held:
   // read separately, a stop between the two reads gives "stopped" with the previous PC.
   const CommandLock lock(this);
   pc = debug_pc_;
   return debug_action_ != DBG_BREAK;
}

void Emulation::Run(int nb_opcodes )
{
   const CommandLock lock(this);
   emulator_engine_->SetRun(true);
   emulator_engine_->SetStepIn(false);  // clear stale step_in_ flag from previous Step()
   if (nb_opcodes == 0)
   {
      debug_action_ = DBG_RUN;
   }
   else
   {
      debug_action_ = DBG_RUN_FIXED_OP;
      nb_opcode_to_run_ = nb_opcodes;

   }
}

void Emulation::AddUpdateListener(IUpdate* listener)
{
   listeners_.push_back(listener);
}

void Emulation::AddScript(std::filesystem::path& path)
{
   std::lock_guard<std::mutex> guard(scripts_mutex_);
   scripts_.push(path);
   
}

void Emulation::ChangeConfiguration (const char* config_name)
{
   const CommandLock lock(this);
   emulator_engine_->LoadConfiguration(config_name);
   emulator_engine_->UpdateFromSettings();
}
