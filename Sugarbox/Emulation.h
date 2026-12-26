#pragma once

#include <atomic>
#include <mutex>
#include <thread>

#include "Machine.h"
#include "Motherboard.h"
#include "Snapshot.h"
#include "ConfigurationManager.h"
#include "ISound.h"
#include "Inotify.h" 
#include "IFrontendSound.h"
#include "IUpdate.h"
#include "Z80Desassember.h"

#include <queue>
#include "CslScript.h"
#include "Log.h"


class INotifier
{
public:
   virtual void DiskLoaded() = 0;
   virtual void DiskInserted(int drive) = 0;
   virtual void DiskEjected() = 0;
};

class IBeakpointNotifier
{
public:
   virtual void NotifyBreak(unsigned int nb_opcodes) = 0;
   virtual void BreakpointEncountered(IBreakpointItem*) = 0;
};

class IDebugerStopped
{
public:
   typedef enum {
      Breakpoint,
      Step,
      Exception,
      Pause,
      Entry,
      Goto,
      FunctionBreakpoint,
      DataBreakpoint,
      InstructionBreakpoint
   } Reason;
   virtual void NotifyStop(Reason) = 0;
};

class Emulation  : public IDirectories, IFdcNotify
{
public :
   Emulation(INotifier* notifier);
   virtual ~Emulation();

   typedef enum 
   {
      TAPE_WAV,
      TAPE_CDT_DRB,
      TAPE_CDT_CSW,
      TAPE_CSW11,
      TAPE_CSW20
   } TapeFormat;

   virtual void ChangeConfig(MachineSettings* settings);
   virtual void AddUpdateListener(IUpdate* listener);

   // 
   Z80Desassember* GetDisassembler(){ return disassembler_; };

   // IFdcNotify
   virtual void ItemLoaded(const char* disk_path, int load_ok, int drive_number);
   virtual void DiskEject();
   virtual void DiskRunning(bool on);
   virtual void TrackChanged(int nb_tracks);

   virtual void Init(IDisplay* display, ISoundFactory* sound, IFrontendSound* sound_mixer, const char* current_path, SugarboxInitialisation& init,
      const char* ini_file = "Sugarbox.ini");
   virtual void Stop();
   virtual void HardReset();
   virtual void Pause();
   virtual bool EmulationRun();
   virtual void EmulationLoop();

   virtual const char* GetBaseDirectory();
   IKeyboard* GetKeyboardHandler();
   unsigned int GetSpeed();
   IFrontendSound* GetSoundMixer() { return sound_mixer_; }

   // Media handling
   bool IsAutoloadEnabled();
   void ToggleAutoload();
   bool IsDiskPresent(unsigned int drive);
   void InsertBlankDisk(int drive, IDisk::DiskType type);
   DataContainer* CanLoad(const char* file, std::vector<MediaManager::MediaType>list_of_types = { MediaManager::MEDIA_DISK, MediaManager::MEDIA_SNA, MediaManager::MEDIA_SNR, MediaManager::MEDIA_TAPE, MediaManager::MEDIA_BIN,MediaManager::MEDIA_CPR ,MediaManager::MEDIA_XPR });
   bool LoadSnapshot(const char* file_path);
   void SaveSnapshot(const char* file_path);
   // Saved at once, on the next instruction boundary (scripts : the emulation does not run between commands)
   bool SaveSnapshotNow(const char* file_path);
   void QuickLoadsnapshot();
   void QuickSavesnapshot();
   bool LoadSnr(const char* path_file);
   void RecordSnr(const char* file_path);
   bool LoadBin(const char* path_file);
   void SaveDiskAs(unsigned int drive_number, const char* file, const FormatType* format_type);
   int LoadDisk(DataContainer* container, unsigned int drive_number = 0, bool differential_load = true);
   int LoadDisk(const char* container, unsigned int drive_number, bool differential_load = true);

   void SaveTapeAs(const char* file, TapeFormat tape_format);
   int LoadTape(const char* file_path);
   int LoadTape(IContainedElement* container);
   int LoadCpr(const char* file_path);
   int LoadXpr(const char* file_path);

   // Tape
   void TapeRecord();
   void TapePlay();
   void TapeFastForward();
   void TapeRewind();
   void TapePause();
   void TapeStop();

   //////////////////////////////////
   // Debug access
   enum
   {
      DBG_NONE,
      DBG_RUN,
      DBG_RUN_FIXED_OP,
      DBG_STEP,
      DBG_BREAK,
      DBG_SCRIPT
   }debug_action_;
   // What the emulation was doing when a script started : it goes back to it once the script is over
   decltype(debug_action_) script_resume_action_ = DBG_NONE;

   void AddNotifier(IBeakpointNotifier*);
   void RemoveNotifier(IBeakpointNotifier*);
   std::list< IBeakpointNotifier*> notifier_list_;

   void AddNotifierDbg(IDebugerStopped*);
   void RemoveNotifierDbg(IDebugerStopped* notifier);
   std::list< IDebugerStopped*> notifier_dbg_list_;

   bool IsRunning();
   bool IsStepping(); // true while a step/run command is in progress
   // Both at once, between two slices of the emulation: whether a command is in progress,
   // and the PC where the emulation stands (valid once stopped)
   bool GetDebugState(unsigned short& pc);
   void Step();
   void StepOver();
   void StepOut();
   void Run( int nb_opcodes = 0);
   void Break();
   unsigned short GetDebugPC() const { return debug_pc_; }
   void SetDebugPC(unsigned short pc) { debug_pc_ = pc; }

   int Disassemble(unsigned short address, char* buffer, int buffer_size);
   std::vector<std::string> GetZ80Registers();
   unsigned int ReadMemory(unsigned short address, unsigned char * buffer, unsigned int size);
   void ClearBreakpoints();
   void CreateBreakpoint(int indice, std::vector<std::string> param);
   void EnableBreakpoint(int bp_number);
   void EnableBreakpoints();
   void DisableBreakpoint(int bp_number);
   void DisableBreakpoints();
   const char* GetStackType(unsigned int index);
   unsigned short GetStackShort(unsigned int index);

   //Auto type
   void AutoType(const char* clipboard);
   // The next disk inserted in a drive runs this file (RUN"name), in place of the file the autoload would choose
   // (even with the autoload off). Set before the disk is inserted : the insertion can be delayed.
   void SetNextRun(const std::string& name);

   EmulatorEngine* GetEngine() 
   {
      return emulator_engine_;
   };

   ConfigurationManager* GetConfigurationManager()
   {
      return &config_manager_;
   }
   
   void ChangeConfiguration(const char* config_name);


   // CSL scripts (CslScript, CPCCore) : run one after the other on the emulation thread. By default a script runs
   // at the speed of the emulation, with the screen, the sound and the user interface alive ; at full speed, it runs
   // as fast as possible (the user interface waits for its end).
   void AddScript(std::filesystem::path& path);
   void SetScriptFullSpeed(bool full_speed) { script_full_speed_ = full_speed; }
   bool ScriptFullSpeed() const { return script_full_speed_; }

   void Lock();
   void Unlock();

   // Holds the machine for a command from any thread: the emulation loop lets it in
   // between two slices. Taking it again on the thread that holds it does nothing, so
   // a command can be called from the emulation thread (scripts) or from within
   // another command.
   class CommandLock
   {
   public:
      explicit CommandLock(Emulation* emulation);
      ~CommandLock();
      CommandLock(const CommandLock&) = delete;
      CommandLock& operator=(const CommandLock&) = delete;
   private:
      Emulation* emulation_;
      bool owned_;
   };

protected:
   void RestartSound();

   // Listener list
   std::vector< IUpdate*> listeners_;

   INotifier* notifier_;

   Motherboard* motherboard_;
   Z80Desassember* disassembler_;

   EmulatorEngine* emulator_engine_;
   CSnapshot sna_handler_;

   ConfigurationManager config_manager_;
   EmulatorSettings emulator_settings_;
   IFrontendSound * sound_mixer_;

   // Autorun
   bool autorun_;
   std::string next_run_;

   // Emulation control
   std::atomic<bool> pause_;

   unsigned nb_opcode_to_run_;

   // Step-over temporary breakpoint
   bool     step_over_bp_active_ = false;
   uint16_t step_over_bp_addr_   = 0;

   // When step-over starts from new_instruction_ state (t_==1), DebugNew re-fetches
   // the CALL opcode via Tick_Fetch_1 and fires the T=4 check — which would match any
   // permanent BP at the CALL address and cause a spurious extra stop.
   // We temporarily remove that BP and restore it once step-over ends.
   bool     step_over_removed_bp_      = false;
   uint16_t step_over_removed_bp_addr_ = 0;

   // Reason for the last stop (used by NotifyStop)
   IDebugerStopped::Reason stop_reason_ = IDebugerStopped::Breakpoint;

   // PC to report to the debugger at the last stop point.
   // - After step/step-over: pc_ (next instruction to execute)
   // - After instruction breakpoint: GetPC() = pc_-1 (the instruction that triggered the BP)
   unsigned short debug_pc_ = 0;


   std::thread* worker_thread_;
   std::atomic<bool> running_thread_;
   std::atomic<bool> emulation_stopped_;

   // Thread synchronisation
   std::atomic<int> commands_waiting_{ 0 };
   std::atomic<std::thread::id> command_owner_;
   std::mutex command_mutex_;
   std::string current_path_;

   // Script
   class CslHost : public ICslHost
   {
   public:
      explicit CslHost(Emulation* emulation) : emulation_(emulation) {}
      void RequestScreenshot(const std::filesystem::path& path) override;
      void Log(const std::string& line) override;
      bool OnSlice(uint64_t emulated_us) override;
   private:
      Emulation* emulation_;
   };
   void RunScripts();
   bool WaitingScript();
   // Between two slices : the commands waiting (user interface, debug server) go through
   void LetCommandsThrough();

   IDisplay* display_ = nullptr;
   std::mutex scripts_mutex_;
   std::queue<std::filesystem::path> scripts_;
   std::atomic<bool> script_full_speed_{ false };
   Log log_;
};
