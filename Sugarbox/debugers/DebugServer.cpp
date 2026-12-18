#ifdef _WIN32
// No min / max macros : std::min and std::max are used
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#pragma comment(lib, "ws2_32.lib")
using socklen_t = int;
#else
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#endif

#include "DebugServer.h"

#include <algorithm>
#include <optional>
#include <set>
#include <iostream>
#include <sstream>
#include <cstring>
#include <fstream>
#include <vector>

#include "ImageWriter.h"

using json = nlohmann::json;

// ─── Bounds of what a client may name ────────────────────────────────────────
// Memory::GetDebugValue and the FDC index fixed arrays with the bank or drive
// they are given and do not check it, so everything that comes from a client
// is checked here first.
static const int kNbExtendedRamBanks = 8;    // Memory::extended_ram_buffer_
static const int kNbUpperRomBanks    = 256;  // Memory::rom_

static bool IsBankInRange(Memory::DbgMemAccess access, long long bank)
{
   switch (access)
   {
   case Memory::MEM_RAM_BANK: return bank >= 0 && bank < kNbExtendedRamBanks;
   case Memory::MEM_ROM_BANK: return bank >= 0 && bank < kNbUpperRomBanks;
   default:                   return true;  // no bank, or masked by the accessor (cart)
   }
}

static bool IsDriveInRange(long long drive)
{
   return drive >= 0 && drive < NB_DRIVES;
}

// ─── Base64 decode ────────────────────────────────────────────────────────────
static std::vector<uint8_t> Base64Decode(const std::string& in)
{
    static const std::string chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> out;
    out.reserve(in.size() * 3 / 4);
    int val = 0, bits = -8;
    for (unsigned char c : in) {
        if (c == '=') break;
        auto pos = chars.find(c);
        if (pos == std::string::npos) continue; // skip whitespace / newlines
        val = (val << 6) | (int)pos;
        bits += 6;
        if (bits >= 0) {
            out.push_back((val >> bits) & 0xFF);
            bits -= 8;
        }
    }
    return out;
}

DebugServer::DebugServer(Emulation* emulation, int port )
   : emulation_(emulation), port_(port)
{
#ifdef _WIN32
   WSADATA wsa;
   WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
   InitSettings();
}

void DebugServer::InitSettings()
{
   setting_defs_.push_back({
      "sound_volume", "Volume", "Volume sonore (0-100)", "INT", 0, 100,
      [this]() -> std::string {
         auto* sm = emulation_->GetSoundMixer();
         if (!sm) return "0";
         return std::to_string(static_cast<int>(sm->GetVolume() * 100.f + 0.5f));
      },
      [this](const std::string& val) {
         auto* sm = emulation_->GetSoundMixer();
         if (!sm) return;
         try {
            int v = std::stoi(val);
            if (v < 0)   v = 0;
            if (v > 100) v = 100;
            sm->SetVolume(v / 100.f);
         } catch (...) {}
      }
   });

   setting_defs_.push_back({
      "autoload", "Autoload", "Charger automatiquement les médias au démarrage", "BOOL", 0, 1,
      [this]() -> std::string {
         return emulation_->IsAutoloadEnabled() ? "true" : "false";
      },
      [this](const std::string& val) {
         bool target = (val == "true" || val == "1");
         if (emulation_->IsAutoloadEnabled() != target)
            emulation_->ToggleAutoload();
      }
   });
}

void DebugServer::HandleGetEmulatorSettings()
{
   json arr = json::array();
   for (auto& s : setting_defs_) {
      json entry;
      entry["variableReglage"] = s.key;
      entry["nomCourt"]        = s.short_name;
      entry["nomLong"]         = s.long_name;
      entry["type"]            = s.type;
      entry["valeur"]          = s.getter();
      if (s.type == "INT") {
         entry["min"] = s.min_val;
         entry["max"] = s.max_val;
      }
      arr.push_back(entry);
   }
   SendResponse({ {"status", "ok"}, {"settings", arr} });
}

void DebugServer::HandleGetEmulatorSetting(const nlohmann::json& request)
{
   std::string key = request.value("variableReglage", "");
   for (auto& s : setting_defs_) {
      if (s.key == key) {
         SendResponse({ {"status", "ok"}, {"variableReglage", key}, {"valeur", s.getter()} });
         return;
      }
   }
   SendResponse({ {"error", "unknown setting"}, {"variableReglage", key} });
}

void DebugServer::HandleSetEmulatorSetting(const nlohmann::json& request)
{
   std::string key = request.value("variableReglage", "");
   std::string val = request.value("valeur", "");
   for (auto& s : setting_defs_) {
      if (s.key == key) {
         s.setter(val);
         SendResponse({ {"status", "ok"}, {"variableReglage", key} });
         return;
      }
   }
   SendResponse({ {"error", "unknown setting"}, {"variableReglage", key} });
}

void DebugServer::HandleSetEmulatorSettings(const nlohmann::json& request)
{
   auto items = request.value("settings", json::array());
   json updated = json::array();
   json errors  = json::array();

   for (auto& item : items) {
      std::string key = item.value("variableReglage", "");
      std::string val = item.value("valeur", "");
      bool found = false;
      for (auto& s : setting_defs_) {
         if (s.key == key) {
            s.setter(val);
            updated.push_back(key);
            found = true;
            break;
         }
      }
      if (!found)
         errors.push_back({ {"variableReglage", key}, {"error", "unknown setting"} });
   }

   json resp = { {"status", errors.empty() ? "ok" : "partial"}, {"updated", updated} };
   if (!errors.empty())
      resp["errors"] = errors;
   SendResponse(resp);
}

DebugServer::~DebugServer()
{
   stop();
#ifdef _WIN32
   WSACleanup();
#endif
}

void DebugServer::StartServer()
{
   running_ = true;
   thread_ = std::thread(&DebugServer::serverThread, this);
   thread_send_ = std::thread(&DebugServer::networkThread, this);
}

bool sendAll(int s, const char* buf, size_t len)
{
    size_t sent = 0;
    while (sent < len)
    {
        int n = send(s, buf + sent, int(len - sent), 0);
        if (n <= 0)
            return false;
        sent += n;
    }
    return true;
}

void DebugServer::networkThread()
{
    while (running_)
    {
      if ( clientSocket_ != -1)
      {
         std::string msg = outgoing_queue_.pop();
         // Empty : pushed by stop() to wake this thread up
         if (msg.empty()) continue;
         std::cout << "Trying to send " << msg << std::endl;
         sendAll(clientSocket_, msg.c_str(), (int)msg.size());
      }
      else
      {
         // sleep
         std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
}

void DebugServer::stop()
{
   running_ = false;

   // Wakes the threads up : accept (server socket closed), and the wait for a message to send.
   // The client thread checks running_ every 100 ms.
   if (serverSocket_ != -1)
   {
#ifdef _WIN32
      closesocket(serverSocket_);
#else
      close(serverSocket_);
#endif
      serverSocket_ = -1;
   }
   outgoing_queue_.push(std::string());

   if (thread_.joinable())
      thread_.join();
   if (thread_send_.joinable())
      thread_send_.join();
}

void DebugServer::serverThread()
{
   serverSocket_ = socket(AF_INET, SOCK_STREAM, 0);
   if (serverSocket_ < 0)
   {
      std::cerr << "Socket creation failed\n";
      return;
   }

   sockaddr_in addr{};
   addr.sin_family = AF_INET;
   addr.sin_addr.s_addr = INADDR_ANY;
   addr.sin_port = htons(port_);

   if (bind(serverSocket_, (sockaddr*)&addr, sizeof(addr)) < 0)
   {
      std::cerr << "Bind failed\n";
      return;
   }

   listen(serverSocket_, 1);

   std::cout << "Z80 Debug server listening on port " << port_ << std::endl;

   while (running_)
   {
      sockaddr_in client{};
      socklen_t len = sizeof(client);
      clientSocket_ = accept(serverSocket_, (sockaddr*)&client, &len);
      if (clientSocket_ < 0)
         continue;

      std::cout << "Debugger connected" << std::endl;
      handleClient(clientSocket_);

#ifdef _WIN32
      closesocket(clientSocket_);
#else
      close(clientSocket_);
#endif
      clientSocket_ = -1;
      std::cout << "Debugger disconnected" << std::endl;
   }
}

void  DebugServer::NotifyStop(IDebugerStopped::Reason reason)
{
   std::string reasonStr;
   switch (reason)
   {
      case IDebugerStopped::Step:                 reasonStr = "step"; break;
      case IDebugerStopped::Pause:                reasonStr = "pause"; break;
      case IDebugerStopped::Entry:                reasonStr = "entry"; break;
      case IDebugerStopped::Exception:            reasonStr = "exception"; break;
      case IDebugerStopped::InstructionBreakpoint: reasonStr = "instruction breakpoint"; break;
      case IDebugerStopped::FunctionBreakpoint:   reasonStr = "function breakpoint"; break;
      case IDebugerStopped::DataBreakpoint:       reasonStr = "data breakpoint"; break;
      default:                                    reasonStr = "breakpoint"; break;
   }

   json j;
   j["type"]  = "event";
   j["event"] = "stopped";
   json body;
   body["reason"] = reasonStr;
   body["threadId"] = 1;
   body["allThreadsStopped"] = true;
   j["body"] = body;

   std::cout << "STOP notified : " << reasonStr << std::endl;
   outgoing_queue_.push(j.dump() + "\n");
}

void DebugServer::NotifyMediaChanged(int drive, bool inserted)
{
   json j;
   j["type"]  = "event";
   j["event"] = "mediaChanged";
   json body;
   body["drive"]    = drive;
   body["inserted"] = inserted;
   j["body"] = body;
   outgoing_queue_.push(j.dump() + "\n");
}

void DebugServer::NotifyFrame()
{
   // Called from the emulation thread on every VSync. Skip the (relatively
   // costly) capture+PNG-encode entirely unless a client actually subscribed.
   if (!screen_subscribed_)
      return;

   json body;
   if (!BuildScreenBody(body))
      return;

   json j;
   j["type"]  = "event";
   j["event"] = "frame";
   j["body"]  = body;
   outgoing_queue_.push(j.dump() + "\n");
}

void DebugServer::handleClient(int clientSocket)
{
   std::string accumulator;
   char chunk[4096];

   // Break emulation
   emulation_->Break();

   while (running_)
   {
      // Waits for data at most 100 ms : a blocking recv is not always woken by a shutdown of
      // the socket from another thread (Windows), and stop() must not wait for the client
      fd_set read_set;
      FD_ZERO(&read_set);
      FD_SET(clientSocket, &read_set);
      timeval timeout = { 0, 100000 };
      const int ready = select(clientSocket + 1, &read_set, nullptr, nullptr, &timeout);
      if (ready == 0)
         continue;
      if (ready < 0)
         break;

      int received = recv(clientSocket, chunk, sizeof(chunk), 0);
      if (received <= 0)
         break;

      accumulator.append(chunk, received);

      // Process every complete newline-delimited JSON line in the buffer.
      // This handles commands larger than a single TCP packet (e.g. loadSnapshot).
      size_t pos;
      while ((pos = accumulator.find('\n')) != std::string::npos)
      {
      std::string requestStr = accumulator.substr(0, pos);
      accumulator.erase(0, pos + 1);
      if (!requestStr.empty() && requestStr.back() == '\r')
         requestStr.pop_back();
      if (requestStr.empty()) continue;

      json request;
      try
      {
         request = json::parse(requestStr);
      }
      catch (...)
      {
         std::cerr << "Invalid JSON received\n";
         continue;
      }

      try
      {
         HandleCommand(request);
      }
      catch (const std::exception& e)
      {
         // A line can be valid JSON and still carry the wrong types (a number where
         // an object is expected, a string for an address...). nlohmann throws on
         // those, and an exception leaving this thread would terminate Sugarbox.
         SendResponse({ {"error", std::string("invalid request: ") + e.what()} });
      }
      } // end inner while (complete lines)
   }

   // Client gone: stop capturing/encoding frames nobody will receive.
   screen_subscribed_ = false;
}

void DebugServer::HandleCommand(nlohmann::json& request)
{
   if (!request.is_object())
   {
      SendResponse({ {"error", "invalid request: not a JSON object"} });
      return;
   }

   json response;

   std::string cmd = request.value("cmd", "");

   // A command that changes the machine, or reads a structure that a disk or tape change
   // reallocates, holds it: the emulation thread is not running a slice meanwhile.
   // Reads of registers, memory and chip registers stay unlocked, as before: while
   // running, a lock waits for the end of the slice, and the panels poll them live.
   static const std::set<std::string> kUnlockedReads = {
      "readRegisters", "getState", "readMemory", "getMemBanks", "evaluate", "disassemble",
      "getCrtcState", "getGateArrayState", "getPsgState", "getPpiState", "getAsicState",
      "getScreen", "subscribeScreen", "unsubscribeScreen",
      "getEmulatorSettings", "getEmulatorSetting", "sendKey", "joystick",
   };
   std::optional<Emulation::CommandLock> lock;
   if (kUnlockedReads.count(cmd) == 0)
   {
      lock.emplace(emulation_);
   }

   std::cout << "Command : " << cmd << std::endl;

   if (cmd == "readRegisters")
   {
      Z80* z80 = emulation_->GetEngine()->GetProc();

      response["AF"]  = z80->af_.w;
      response["AF'"] = z80->af_p_.w;
      response["BC"]  = z80->bc_.w;
      response["BC'"] = z80->bc_p_.w;
      response["DE"]  = z80->de_.w;
      response["DE'"] = z80->de_p_.w;
      response["HL"]  = z80->hl_.w;
      response["HL'"] = z80->hl_p_.w;
      response["IX"]  = z80->ix_.w;
      response["IY"]  = z80->iy_.w;
      response["SP"]  = z80->sp_;
      response["PC"]  = emulation_->GetDebugPC();
      response["I"]   = z80->ir_.b.h;
      response["R"]   = z80->ir_.b.l;
      SendResponse(response);
   }
   else if (cmd == "getState")
   {
      Z80* z80 = emulation_->GetEngine()->GetProc();
      json response;

      // To choose which bank is used
      // PC : source:address. 

      unsigned short pc = 0;
      const bool stepping = emulation_->GetDebugState(pc);
      response["pc"] = pc;
      response["sp"] = z80->sp_;

      response["running"] = stepping ? "true" : "false";
      SendResponse(response);
   }
   else if (cmd == "step")
   {
      response = { {"status", "ok"} };
      SendResponse(response);
      emulation_->StepOver();
   }
   else if (cmd == "stepIn")
   {
      response = { {"status", "ok"} };
      SendResponse(response);
      emulation_->Step();
   }
   else if (cmd == "stepOut")
   {
      response = { {"status", "ok"} };
      SendResponse(response);
      emulation_->StepOut();
   }
   else if (cmd == "halt")
   {
      response = { {"status", "ok"} };
      SendResponse(response);
      emulation_->Break();
   }
   else if (cmd == "setPC")
   {
      uint16_t pc = static_cast<uint16_t>(request.value("address", 0));
      emulation_->GetEngine()->GetProc()->PrepareForFetch(pc);
      emulation_->SetDebugPC(pc);
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "setRegisters")
   {
      Z80* z80 = emulation_->GetEngine()->GetProc();
      if (request.contains("pc")) {
         uint16_t newPc = static_cast<uint16_t>(request["pc"]);
         z80->PrepareForFetch(newPc);
         emulation_->SetDebugPC(newPc);
      }
      if (request.contains("sp"))  z80->sp_    = static_cast<uint16_t>(request["sp"]);
      if (request.contains("af"))  z80->af_.w  = static_cast<uint16_t>(request["af"]);
      if (request.contains("bc"))  z80->bc_.w  = static_cast<uint16_t>(request["bc"]);
      if (request.contains("de"))  z80->de_.w  = static_cast<uint16_t>(request["de"]);
      if (request.contains("hl"))  z80->hl_.w  = static_cast<uint16_t>(request["hl"]);
      if (request.contains("ix"))  z80->ix_.w  = static_cast<uint16_t>(request["ix"]);
      if (request.contains("iy"))  z80->iy_.w  = static_cast<uint16_t>(request["iy"]);
      if (request.contains("af'")) z80->af_p_.w = static_cast<uint16_t>(request["af'"]);
      if (request.contains("bc'")) z80->bc_p_.w = static_cast<uint16_t>(request["bc'"]);
      if (request.contains("de'")) z80->de_p_.w = static_cast<uint16_t>(request["de'"]);
      if (request.contains("hl'")) z80->hl_p_.w = static_cast<uint16_t>(request["hl'"]);
      if (request.contains("i"))   z80->ir_.b.h = static_cast<uint8_t>(request["i"]);
      if (request.contains("r"))   z80->ir_.b.l = static_cast<uint8_t>(request["r"]);
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "continue")
   {
      response = { {"status", "running"} };
      SendResponse(response);
      emulation_->Run();
   }
   else if (cmd == "readMemory")
   {
      HandleReadMemory (request);
   }
   else if (cmd == "getMemBanks")
   {
      HandleGetMemBanks();
   }
   else if (cmd == "writeMemory")
   {
      uint16_t address = request.value("address", 0);
      const auto& bytes = request["bytes"];
      Memory* mem = emulation_->GetEngine()->GetMem();
      for (size_t i = 0; i < bytes.size(); i++)
      {
         uint16_t dest = static_cast<uint16_t>(address + i);
         mem->SetDbg(dest, static_cast<unsigned char>(bytes[i]), dest >> 14);
      }
      response = { {"status", "ok"}, {"written", (int)bytes.size()} };
      SendResponse(response);
   }
   else if (cmd == "evaluate")
   {
      std::string expr = request.value("expression", "");
      Z80* z80 = emulation_->GetEngine()->GetProc();

      // Normalize to uppercase
      std::string up = expr;
      std::transform(up.begin(), up.end(), up.begin(), ::toupper);

      std::string text;

      auto hex16 = [](uint16_t v) -> std::string {
         char buf[8];
         snprintf(buf, sizeof(buf), "0x%04X", v);
         return buf;
      };
      auto hex8 = [](unsigned char v) -> std::string {
         char buf[6];
         snprintf(buf, sizeof(buf), "0x%02X", v);
         return buf;
      };

      if      (up == "AF")  text = hex16(z80->af_.w);
      else if (up == "AF'") text = hex16(z80->af_p_.w);
      else if (up == "BC")  text = hex16(z80->bc_.w);
      else if (up == "BC'") text = hex16(z80->bc_p_.w);
      else if (up == "DE")  text = hex16(z80->de_.w);
      else if (up == "DE'") text = hex16(z80->de_p_.w);
      else if (up == "HL")  text = hex16(z80->hl_.w);
      else if (up == "HL'") text = hex16(z80->hl_p_.w);
      else if (up == "IX")  text = hex16(z80->ix_.w);
      else if (up == "IY")  text = hex16(z80->iy_.w);
      else if (up == "SP")  text = hex16(z80->sp_);
      else if (up == "PC")  text = hex16(z80->new_instruction_ ? z80->pc_ : z80->GetPC());
      else if (up == "A")   text = hex8(z80->af_.b.h);
      else if (up == "F")   text = hex8(z80->af_.b.l);
      else if (up == "B")   text = hex8(z80->bc_.b.h);
      else if (up == "C")   text = hex8(z80->bc_.b.l);
      else if (up == "D")   text = hex8(z80->de_.b.h);
      else if (up == "E")   text = hex8(z80->de_.b.l);
      else if (up == "H")   text = hex8(z80->hl_.b.h);
      else if (up == "L")   text = hex8(z80->hl_.b.l);
      else if (up == "I")   text = hex8(z80->ir_.b.h);
      else if (up == "R")   text = hex8(z80->ir_.b.l);
      else {
         // Try to parse as [mode:]address
         // Syntax:
         //   0x4000 / 16384        → MEM_READ (default)
         //   read:0x4000           → MEM_READ
         //   write:0x4000          → MEM_WRITE
         //   ram:0x4000            → MEM_RAM_LOWER_BANK
         //   ram[N]:0x4000         → MEM_RAM_BANK, bank N
         //   rom:0x0000            → MEM_LOWER_ROM
         //   rom[N]:0x0000         → MEM_ROM_BANK, slot N
         //   cart[N]:0x0000        → MEM_CART_SLOT, slot N
         Memory::DbgMemAccess access = Memory::MEM_READ;
         unsigned int bank_data = 0;
         std::string addr_str = expr;
         bool parse_ok = true;

         auto colon = up.find(':');
         if (colon != std::string::npos) {
            std::string prefix = up.substr(0, colon);
            addr_str = expr.substr(colon + 1);

            auto lb = prefix.find('[');
            auto rb = prefix.find(']');
            if (lb != std::string::npos && rb != std::string::npos) {
               try { bank_data = std::stoul(prefix.substr(lb + 1, rb - lb - 1)); }
               catch (...) { parse_ok = false; }
               prefix = prefix.substr(0, lb);
            }

            if      (prefix == "READ")  access = Memory::MEM_READ;
            else if (prefix == "WRITE") access = Memory::MEM_WRITE;
            else if (prefix == "RAM")   access = (lb != std::string::npos) ? Memory::MEM_RAM_BANK : Memory::MEM_RAM_LOWER_BANK;
            else if (prefix == "ROM")   access = (lb != std::string::npos) ? Memory::MEM_ROM_BANK : Memory::MEM_LOWER_ROM;
            else if (prefix == "CART")  access = Memory::MEM_CART_SLOT;
            else                        parse_ok = false;
         }

         if (parse_ok && !IsBankInRange(access, bank_data))
            parse_ok = false;

         if (parse_ok) {
            try {
               uint32_t addr = std::stoul(addr_str, nullptr, 0);
               unsigned char byte = 0;
               emulation_->GetEngine()->GetMem()->GetDebugValue(&byte, addr & 0xFFFF, 1, access, bank_data);
               text = hex8(byte) + " @ " + hex16(static_cast<uint16_t>(addr));
            } catch (...) { text = "?"; }
         } else {
            text = "?";
         }
      }

      response = { {"text", text} };
      SendResponse(response);
   }
   else if (cmd == "loadSnapshot")
   {
      bool ok = false;
      std::string errmsg;

      if (request.contains("data"))
      {
         // Inline base64 payload — decode to a temp file then load
         std::string b64 = request.value("data", "");
         auto bytes = Base64Decode(b64);

         // Write temp file
         std::string tmpPath;
#ifdef _WIN32
         char tmpBuf[MAX_PATH];
         GetTempPathA(MAX_PATH, tmpBuf);
         tmpPath = std::string(tmpBuf) + "sugarbox_dap.sna";
#else
         tmpPath = "/tmp/sugarbox_dap.sna";
#endif
         {
            std::ofstream f(tmpPath, std::ios::binary | std::ios::trunc);
            if (f) f.write(reinterpret_cast<const char*>(bytes.data()), bytes.size());
            else   errmsg = "cannot write temp file: " + tmpPath;
         }
         if (errmsg.empty())
         {
            ok = emulation_->LoadSnapshot(tmpPath.c_str());
            if (!ok) errmsg = "snapshot load failed (from inline data)";
            std::remove(tmpPath.c_str());
         }
      }
      else
      {
         // Legacy path-based load
         std::string path = request.value("path", "");
         ok = emulation_->LoadSnapshot(path.c_str());
         if (!ok) errmsg = "snapshot load failed: " + path;
      }

      response = { {"status", ok ? "ok" : "error"} };
      if (!ok) response["message"] = errmsg;
      SendResponse(response);
   }
   else if (cmd == "reset")
   {
      emulation_->HardReset();
      emulation_->Break();
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "setBreakpoints")
   {
      emulation_->GetEngine()->CleanBreakpoints();
      const auto& bps = request.value("breakpoints", json::array());
      for (const auto& bp : bps)
      {
         uint16_t address = static_cast<uint16_t>(bp.value("address", 0));
         emulation_->GetEngine()->AddBreakpoint(address);
      }
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "disassemble")
   {
      uint16_t pc        = static_cast<uint16_t>(request.value("address", 0));
      unsigned int count = request.value("count", 0);

      // Optional source: memType = "read"|"write"|"ram"|"rom"|"cart", bank = int
      std::string memType = request.value("memType", "read");
      int         bank    = request.value("bank", -1);

      std::string up = memType;
      std::transform(up.begin(), up.end(), up.begin(), ::toupper);

      Memory* mem = emulation_->GetEngine()->GetMem();

      // Determine access mode (mirrors HandleReadMemory logic)
      Memory::DbgMemAccess access = Memory::MEM_READ;
      if      (up == "WRITE") access = Memory::MEM_WRITE;
      else if (up == "RAM"  && bank < 0) access = Memory::MEM_RAM_LOWER_BANK;
      else if (up == "RAM"  )            access = Memory::MEM_RAM_BANK;
      else if (up == "ROM"  && bank < 0) access = Memory::MEM_LOWER_ROM;
      else if (up == "ROM"  )            access = Memory::MEM_ROM_BANK;
      else if (up == "CART" )            access = Memory::MEM_CART_SLOT;

      if (!IsBankInRange(access, bank))
      {
         response = { {"error", "invalid bank"} };
         SendResponse(response);
         return;
      }

      // For non-READ sources: read the whole address space into a local buffer.
      // ROM banks are 0x4000 bytes; READ/WRITE and the RAM pages (lower 64 KB and each
      // expansion page) span 0x10000.
      // Always snapshot even for MEM_READ: Memory::Get() has a bank-switching
      // side effect (SwitchBank) that corrupts the active cartridge bank when
      // the disassembler reads sequentially across bank boundaries.
      const uint32_t BUF_SIZE = (access == Memory::MEM_READ || access == Memory::MEM_WRITE
                                 || access == Memory::MEM_RAM_LOWER_BANK
                                 || access == Memory::MEM_RAM_BANK)
                                ? 0x10000u : 0x4000u;
      std::vector<unsigned char> bankBuf(BUF_SIZE, 0);
      mem->GetDebugValue(bankBuf.data(), 0,
                         BUF_SIZE,
                         access,
                         static_cast<unsigned int>(bank < 0 ? 0 : bank));

      Z80Desassember* dasm = emulation_->GetDisassembler();

      auto readByte = [&bankBuf, BUF_SIZE](unsigned short a) -> unsigned char {
         return bankBuf[a % BUF_SIZE];
      };

      json arr = json::array();
      for (unsigned int i = 0; i < count; i++)
      {
         char mnemonic[16], argument[16];
         int increment = dasm->DasmMnemonicEx(pc, readByte, mnemonic, argument);
         if (increment <= 0) increment = 1;

         // Format: "MNEMONIC ARGUMENT" in a fixed-width field
         char out_buffer[128];
         std::snprintf(out_buffer, sizeof(out_buffer), "%s %s", mnemonic, argument);

         // Raw bytes for hex/ASCII display column
         int byteCount = (increment <= 4) ? increment : 1;
         json bytesArr = json::array();
         for (int b = 0; b < byteCount; b++)
            bytesArr.push_back(readByte(static_cast<uint16_t>(pc + b)));

         arr.push_back({
            { "address",     pc          },
            { "instruction", out_buffer  },
            { "bytes",       bytesArr    }
         });
         pc += static_cast<uint16_t>(increment);
      }
      response = {
         { "type",         "response"    },
         { "command",      "disassemble" },
         { "instructions", arr           },
      };
      SendResponse(response);
   }
   else if (cmd == "getCrtcState")
   {
      HandleGetCrtcState();
   }
   else if (cmd == "getGateArrayState")
   {
      HandleGetGateArrayState();
   }
   else if (cmd == "getPsgState")
   {
      HandleGetPsgState();
   }
   else if (cmd == "getPpiState")
   {
      HandleGetPpiState();
   }
   else if (cmd == "getFdcState")
   {
      HandleGetFdcState();
   }
   else if (cmd == "getTapeState")
   {
      HandleGetTapeState();
   }
   else if (cmd == "getAsicState")
   {
      HandleGetAsicState();
   }
   else if (cmd == "getTrackRaw")
   {
      HandleGetTrackRaw(request);
   }
   else if (cmd == "getTapeSignal")
   {
      HandleGetTapeSignal();
   }
   else if (cmd == "getScreen")
   {
      HandleGetScreen();
   }
   else if (cmd == "subscribeScreen")
   {
      screen_subscribed_ = true;
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "unsubscribeScreen")
   {
      screen_subscribed_ = false;
      response = { {"status", "ok"} };
      SendResponse(response);
   }
   else if (cmd == "insertDisk")
   {
      int drive = request.value("drive", 0);
      std::string path = request.value("path", "");
      if (!IsDriveInRange(drive))
      {
         SendResponse({ {"error", "invalid drive"} });
         return;
      }
      int result = emulation_->LoadDisk(path.c_str(), drive, false);
      json resp;
      if (result == 0)
         resp = { {"status", "ok"} };
      else
         resp = { {"error", "LoadDisk failed"}, {"code", result} };
      SendResponse(resp);
   }
   else if (cmd == "insertTape")
   {
      std::string path = request.value("path", "");
      int result = emulation_->LoadTape(path.c_str());
      json resp;
      if (result == 0)
         resp = { {"status", "ok"} };
      else
         resp = { {"error", "LoadTape failed"}, {"code", result} };
      SendResponse(resp);
   }
   else if (cmd == "listDevices")
   {
      HandleListDevices();
   }
   else if (cmd == "getDevice")
   {
      HandleGetDevice(request);
   }
   else if (cmd == "plugDevice")
   {
      HandlePlugDevice(request);
   }
   else if (cmd == "unplugDevice")
   {
      HandleUnplugDevice(request);
   }
   else if (cmd == "setDeviceSetting")
   {
      HandleSetDeviceSetting(request);
   }
   else if (cmd == "pressDeviceButton")
   {
      HandlePressDeviceButton(request);
   }
   else if (cmd == "setRomBoardSocket")
   {
      // A ROM file in a socket of the ROM board (relative to the ROM directory, or absolute) ; "" empties it
      auto socket_it = request.find("socket");
      auto path_it = request.find("path");
      if (socket_it == request.end() || !socket_it->is_number_integer() || path_it == request.end() || !path_it->is_string()
         || socket_it->get<int>() < 0 || socket_it->get<int>() >= RomBoard::kNbSockets)
      {
         SendResponse({ {"error", "expected a socket (0-15) and a path"} });
         return;
      }
      if (!emulation_->GetEngine()->LoadRomBoardSocket(socket_it->get<int>(), path_it->get<std::string>()))
      {
         SendResponse({ {"error", "cannot read the ROM file"} });
         return;
      }
      SendResponse({ {"status", "ok"} });
   }
   else if (cmd == "multifaceStop")
   {
      Motherboard* board = emulation_->GetEngine()->GetMotherboard();
      if (!board->GetExpansionPort()->IsPlugged(board->GetMultiface()))
      {
         SendResponse({ {"error", "the Multiface II is not plugged"} });
         return;
      }
      // Same as pressDeviceButton {id: "multiface2", key: "Stop"} : taken between two instructions, when the
      // emulation runs
      emulation_->GetEngine()->PressDeviceButton("multiface2", "Stop");
      SendResponse({ {"status", "ok"} });
   }
   else if (cmd == "savePrinterOutput")
   {
      HandleSavePrinterOutput(request);
   }
   else if (cmd == "clearPrinterOutput")
   {
      emulation_->GetEngine()->GetMotherboard()->GetDmp2000()->Clear();
      SendResponse({ {"status", "ok"} });
   }
   else if (cmd == "getEmulatorSettings")
   {
      HandleGetEmulatorSettings();
   }
   else if (cmd == "getEmulatorSetting")
   {
      HandleGetEmulatorSetting(request);
   }
   else if (cmd == "setEmulatorSetting")
   {
      HandleSetEmulatorSetting(request);
   }
   else if (cmd == "setEmulatorSettings")
   {
      HandleSetEmulatorSettings(request);
   }
   else if (cmd == "sendKey")
   {
      int line    = request.value("line", -1);
      int bit     = request.value("bit", -1);
      bool pressed = request.value("pressed", false);
      if (line >= 0 && line <= 9 && bit >= 0 && bit <= 7)
      {
         IKeyboard* kb = emulation_->GetKeyboardHandler();
         unsigned int scanCode = kb->GetScanCode(
            static_cast<unsigned int>(line),
            static_cast<unsigned int>(bit));
         kb->SendScanCode(scanCode, pressed);
         response = { {"status", "ok"} };
      }
      else
      {
         response = { {"error", "invalid line/bit"} };
      }
      SendResponse(response);
   }
   else if (cmd == "joystick")
   {
      // State of the host buttons of a joystick port (0 or 1), as the gamepad gives it:
      // bits = IKeyboardHandler::joy_up | joy_down | joy_left | joy_right | joy_but1..3 (0 = all released).
      // The device latches it once a frame, like a key.
      int joy = request.value("joy", 0);
      int bits = request.value("bits", -1);
      if ((joy == 0 || joy == 1) && bits >= 0 && bits <= 0x7F)
      {
         emulation_->GetKeyboardHandler()->JoystickAction(static_cast<unsigned int>(joy), static_cast<unsigned int>(bits));
         response = { {"status", "ok"} };
      }
      else
      {
         response = { {"error", "invalid joy/bits"} };
      }
      SendResponse(response);
   }
   else
   {
      response = { {"error", "unknown command"} };
      SendResponse(response);
   }
}

void DebugServer::HandleReadMemory(const nlohmann::json& request)
{
    uint32_t address = request.value("address", 0);
    uint32_t size    = request.value("size", 0);

    // Cap to Z80 address space
    if (size > 65536) size = 65536;

    // Optional source selection: type = "read"|"write"|"ram"|"rom"|"cart"
    // bank = bank/slot index (used by ram/rom/cart)
    std::string type  = request.value("memType", "read");
    unsigned int bank = request.value("bank", 0);

    // Normalize to uppercase for comparison
    std::string up = type;
    std::transform(up.begin(), up.end(), up.begin(), ::toupper);

    Memory* mem = emulation_->GetEngine()->GetMem();
    Memory::DbgMemAccess access = Memory::MEM_READ;
    if      (up == "WRITE") access = Memory::MEM_WRITE;
    else if (up == "RAM"  && bank == (unsigned int)-1) access = Memory::MEM_RAM_LOWER_BANK;
    else if (up == "RAM"  ) access = Memory::MEM_RAM_BANK;
    else if (up == "ROM"  && bank == (unsigned int)-1) access = Memory::MEM_LOWER_ROM;
    else if (up == "ROM"  ) access = Memory::MEM_ROM_BANK;
    else if (up == "CART" ) access = Memory::MEM_CART_SLOT;

    if (!IsBankInRange(access, bank))
    {
        SendResponse({ {"error", "invalid bank"} });
        return;
    }

    std::vector<unsigned char> buf(size, 0);
    mem->GetDebugValue(buf.data(), static_cast<uint16_t>(address & 0xFFFF), size, access, bank);

    json bytes = json::array();
    for (uint32_t i = 0; i < size; i++)
        bytes.push_back(buf[i]);

    json response = { { "bytes", bytes } };
    SendResponse(response);
}

void DebugServer::HandleGetMemBanks()
{
    Memory* mem = emulation_->GetEngine()->GetMem();
    json sources = json::array();

    // ── Always available ──────────────────────────────────────────────────────
    sources.push_back({ {"type","read"}, {"bank",-1}, {"label","Memory (Read)"},  {"maxAddr",0xFFFF} });
    sources.push_back({ {"type","write"},{"bank",-1}, {"label","Memory (Write)"}, {"maxAddr",0xFFFF} });
    sources.push_back({ {"type","ram"}, {"bank",-1},  {"label","RAM lower bank"}, {"maxAddr",0xFFFF} });

    // ── Extended RAM banks (up to 8) ──────────────────────────────────────────
    bool* ramAvail = mem->GetAvailableRam();
    int nbRam = 0;
    for (int i = 0; i < kNbExtendedRamBanks; i++)
    {
        if (ramAvail && ramAvail[i])
        {
            char label[32];
            snprintf(label, sizeof(label), "RAM bank %d", i);
            sources.push_back({ {"type","ram"}, {"bank",i}, {"label",label}, {"maxAddr",0x3FFF} });
            nbRam++;
        }
    }

    // ── Lower ROM ─────────────────────────────────────────────────────────────
    bool hasLowerRom = mem->IsLowerRomLoaded();
    std::cout << "[getMemBanks] lower_rom_available=" << hasLowerRom << std::endl;
    if (hasLowerRom)
        sources.push_back({ {"type","rom"}, {"bank",-1}, {"label","Lower ROM (OS)"}, {"maxAddr",0x3FFF} });

    // ── Upper ROM banks (0-255) ───────────────────────────────────────────────
    bool* romAvail = mem->GetAvailableROM();
    int nbRom = 0;
    for (int i = 0; i < kNbUpperRomBanks; i++)
    {
        if (romAvail && romAvail[i])
        {
            char label[32];
            snprintf(label, sizeof(label), "ROM bank %d", i);
            sources.push_back({ {"type","rom"}, {"bank",i}, {"label",label}, {"maxAddr",0x3FFF} });
            std::cout << "[getMemBanks] ROM bank " << i << " available" << std::endl;
            nbRom++;
        }
    }

    // ── Cartridge slots (0-31) ────────────────────────────────────────────────
    bool* cartAvail = mem->GetAvailableCartridgeSlot();
    int nbCart = 0;
    for (int i = 0; i < 32; i++)
    {
        if (cartAvail && cartAvail[i])
        {
            char label[32];
            snprintf(label, sizeof(label), "Cart slot %d", i);
            sources.push_back({ {"type","cart"}, {"bank",i}, {"label",label}, {"maxAddr",0x3FFF} });
            nbCart++;
        }
    }

    std::cout << "[getMemBanks] total: " << sources.size()
              << " (lowerROM=" << hasLowerRom
              << " upperROMs=" << nbRom
              << " extRAMs=" << nbRam
              << " cart=" << nbCart << ")" << std::endl;

    json response = { {"sources", sources} };
    SendResponse(response);
}

void DebugServer::SendResponse(json response)
{
   std::string out = response.dump() + "\n";
   outgoing_queue_.push(out);
}

// ─── Hardware state handlers ──────────────────────────────────────────────────

void DebugServer::HandleGetCrtcState()
{
    CRTC* crtc = emulation_->GetEngine()->GetCRTC();
    bool  isPlus = emulation_->GetEngine()->IsPLUS();

    json regs  = json::array();
    json masks = json::array();
    for (int i = 0; i < 18; i++) {
        regs.push_back(crtc->registers_list_[i]);
        masks.push_back(crtc->registers_mask_[i]);
    }

    json resp;
    resp["registers"]   = regs;
    resp["masks"]       = masks;
    resp["crtcType"]    = static_cast<int>(crtc->type_crtc_);
    resp["isPlus"]      = isPlus;
    resp["addrReg"]     = crtc->adddress_register_;
    resp["statusReg"]   = crtc->status_register_;
    resp["hcc"]         = crtc->hcc_;
    resp["vlc"]         = crtc->vlc_;
    resp["vcc"]         = crtc->vcc_;
    resp["vertAdj"]     = crtc->vertical_adjust_counter_;
    resp["ma"]          = crtc->ma_;
    resp["hPulse"]      = crtc->horinzontal_pulse_;
    // VSYNC width counter C3h in lines : the CRTC 1 counts half lines (CPCCore CRTC_1.cpp)
    resp["vertPulse"]   = (crtc->type_crtc_ == CRTC::UM6845R) ? (crtc->scanline_vbl_ >> 1) : crtc->scanline_vbl_;
    resp["r52"]         = emulation_->GetEngine()->GetVGA()->interrupt_counter_;
    resp["beamX"]       = emulation_->GetEngine()->GetMonitor()->GetX();
    resp["beamY"]       = emulation_->GetEngine()->GetMonitor()->GetY();
    resp["hSyncActive"] = emulation_->GetEngine()->GetSig()->h_sync_;
    resp["vSyncActive"] = emulation_->GetEngine()->GetSig()->v_sync_;
    SendResponse(resp);
}

// ─── Screen capture ─────────────────────────────────────────────────────────

bool DebugServer::BuildScreenBody(nlohmann::json& body)
{
    IDisplay* display = emulation_->GetEngine()->GetMonitor()->screen_;
    if (!display)
        return false;

    std::vector<unsigned char> rgba;
    int width = 0, height = 0;
    if (!display->CaptureFrameRGBA(rgba, width, height) || width <= 0 || height <= 0)
        return false;

    std::vector<unsigned char> png;
    if (!ImageWriter::EncodePng(rgba.data(), width, height, png))
        return false;

    body["format"] = "png";
    body["width"]  = width;
    body["height"] = height;
    body["data"]   = ImageWriter::Base64(png);
    return true;
}

void DebugServer::HandleGetScreen()
{
    json body;
    if (!BuildScreenBody(body))
    {
        json resp = { {"error", "screen capture unavailable"} };
        SendResponse(resp);
        return;
    }
    SendResponse(body);
}

void DebugServer::HandleGetGateArrayState()
{
    GateArray* ga  = emulation_->GetEngine()->GetVGA();
    Memory*    mem = emulation_->GetEngine()->GetMem();

    json inks    = json::array();
    json inkRegs = json::array();
    for (int i = 0; i < 16; i++)
    {
        inks.push_back(ga->ink_list_[i]);
        inkRegs.push_back(ga->ink_regs_[i]);
    }

    // ── Memory windows (4 x 16 KB) ────────────────────────────────────────────
    static const unsigned int WINDOW_BASE[4] = { 0x0000, 0x4000, 0x8000, 0xC000 };
    json memWindows = json::array();
    for (int w = 0; w < 4; w++)
    {
        Memory::WindowInfo wi = mem->GetWindowInfo(w);
        json win;
        win["base"]       = WINDOW_BASE[w];
        win["readType"]   = wi.readType;
        win["readIndex"]  = wi.readIndex;
        win["writeType"]  = wi.writeType;
        win["writeIndex"] = wi.writeIndex;
        memWindows.push_back(win);
    }

    json resp;
    resp["mode"]             = ga->screen_mode_;
    resp["pen"]              = ga->pen_r_;
    resp["inks"]             = inks;
    resp["inkRegs"]          = inkRegs;
    resp["border"]           = ga->video_border_[0];
    resp["borderReg"]        = ga->border_reg_;
    resp["interruptCounter"] = ga->interrupt_counter_;
    resp["interruptRaised"]  = ga->interrupt_raised_;
    resp["asicLocked"]       = (ga->unlocked_ == false);
    resp["lowerRomEnabled"]  = mem->IsLowerRomConnected();
    resp["upperRomEnabled"]  = mem->IsUpperRomConnected();
    resp["selectedRom"]      = mem->GetSelectedRom();
    resp["ramBankConfig"]    = mem->GetRamBankConfig();
    resp["memWindows"]       = memWindows;
    SendResponse(resp);
}

void DebugServer::HandleGetPsgState()
{
    Ay8912* psg = emulation_->GetEngine()->GetPSG();
    const unsigned char* rawRegs = psg->GetRegisters();

    json regs = json::array();
    for (int i = 0; i < 16; i++)
        regs.push_back(rawRegs[i]);

    json resp;
    resp["registers"] = regs;
    resp["chanAFreq"] = psg->GetChanAFreq();
    resp["chanBFreq"] = psg->GetChanBFreq();
    resp["chanCFreq"] = psg->GetChanCFreq();
    resp["noiseFreq"] = psg->GetNoiseFreq();
    resp["mixer"]     = psg->GetMixer();
    resp["chanAVol"]  = psg->GetChanAVol();
    resp["chanBVol"]  = psg->GetChanBVol();
    resp["chanCVol"]  = psg->GetChanCVol();
    resp["envFreq"]   = psg->GetEnvFreq();
    resp["envShape"]  = psg->GetEnvShape();
    resp["portA"]     = psg->GetPortA();
    resp["portB"]     = psg->GetPortB();
    SendResponse(resp);
}

void DebugServer::HandleGetPpiState()
{
    PPI8255* ppi = emulation_->GetEngine()->GetPPI();

    json resp;
    resp["portA"]        = ppi->port_a_;
    resp["portB"]        = ppi->port_b_;
    resp["portC"]        = ppi->port_c_;
    resp["controlWord"]  = ppi->control_word_.byte;
    SendResponse(resp);
}

void DebugServer::HandleGetFdcState()
{
    FDC* fdc = emulation_->GetEngine()->GetFDC();

    json resp;
    resp["mainStatus"]   = fdc->GetMainStatus();
    resp["status0"]      = fdc->GetDebugStatus0();
    resp["status1"]      = fdc->GetDebugStatus1();
    resp["status2"]      = fdc->GetDebugStatus2();
    resp["status3"]      = fdc->GetDebugStatus3();
    resp["currentDrive"] = fdc->GetCurrentDrive();
    resp["motorOn"]      = fdc->IsMotorOn();

    json drives = json::array();
    for (int d = 0; d < 2; d++) {
        json drv;
        int  track = fdc->GetCurrentTrack(d);
        int  side  = fdc->GetCurrentSide(d);
        drv["present"]        = fdc->IsDiskPresent(d);
        drv["writeProtected"] = fdc->IsDiskWriteProtected(d);
        drv["track"]          = track;
        drv["sector"]         = fdc->GetCurrentSector(d);
        drv["side"]           = side;
        drv["nbTracks"]       = fdc->GetNbTracks(d, 0);
        const char* path = fdc->GetDiskPath(d);
        drv["path"]           = path ? path : "";

        // Track analysis for current track
        IDisk* disk = fdc->GetIDisk(d);
        if (disk && fdc->IsDiskPresent(d)) {
            IDisk::Track trackBuf;
            disk->GetTrackInfo(side, track, &trackBuf);

            json sectors = json::array();
            for (const auto& s : trackBuf.list_sector_) {
                json sec;
                sec["c"]       = s.c;
                sec["h"]       = s.h;
                sec["r"]       = s.r;
                sec["n"]       = s.n;
                sec["size"]    = s.real_size;
                sec["hdrCrc"]  = s.chrn_crc_ok;
                sec["dataCrc"] = s.data_crc_ok;
                sec["st1"]     = s.status1;
                sec["st2"]     = s.status2;
                sec["deleted"] = !!(s.status2 & 0x40);
                sectors.push_back(sec);
            }
            drv["sectors"]   = sectors;
            drv["trackSize"] = trackBuf.full_size_;
            drv["gap3"]      = trackBuf.gap3_size_;
            drv["nbSides"]   = disk->GetNumberOfSide();
        } else {
            drv["sectors"]   = json::array();
            drv["trackSize"] = 0;
            drv["gap3"]      = 0;
            drv["nbSides"]   = 0;
        }

        drives.push_back(drv);
    }
    resp["drives"] = drives;
    SendResponse(resp);
}

void DebugServer::HandleGetTapeState()
{
    CTape* tape = emulation_->GetEngine()->GetTape();

    json blocks = json::array();
    int nbBlocks = tape->GetNbBlocks();
    for (int i = 0; i < nbBlocks; i++) {
        json blk;
        blk["index"]    = i;
        blk["position"] = tape->GetBlockPosition(i);
        const char* txt = tape->GetTextBlock(i);
        blk["text"]     = txt ? txt : "";
        blocks.push_back(blk);
    }

    const char* path = tape->GetTapePath();
    json resp;
    resp["path"]             = path ? path : "";
    resp["inserted"]         = tape->IsTapeInserted();
    resp["motor"]            = tape->GetMotor();
    resp["play"]             = tape->IsPlayOn();
    resp["record"]           = tape->IsRecordOn();
    resp["counter"]          = tape->GetCounter();
    resp["length"]           = tape->LengthOfTape();
    resp["currentBlock"]     = tape->GetCurrentBlock();
    resp["currentBlockType"] = tape->GetCurrentBlockType();
    resp["tapePos"]          = tape->GetTapePosition();
    resp["nbInversions"]     = tape->GetNbInversions();
    resp["blocks"]           = blocks;
    SendResponse(resp);
}

void DebugServer::HandleGetTapeSignal()
{
    CTape* tape = emulation_->GetEngine()->GetTape();

    json resp;
    if (!tape->IsTapeInserted() || tape->GetNbInversions() == 0) {
        resp["error"] = "No tape signal";
        SendResponse(resp);
        return;
    }

    unsigned int pos   = tape->GetTapePosition();
    unsigned int total = tape->GetNbInversions();

    // Window: 800 pulses before, 1200 after current position
    unsigned int from = (pos > 800)  ? pos - 800  : 0;
    unsigned int to   = std::min(pos + 1200, total);

    json pulses = json::array();
    for (unsigned int i = from; i < to; i++) {
        CTape::DebugFlux f;
        if (!tape->GetFlux(i, f)) break;
        json p;
        p["len"]  = f.length;
        p["at"]   = f.place;
        p["bt"]   = f.blockType;
        p["hi"]   = f.high;
        p["bn"]   = f.blockNumber;
        pulses.push_back(p);
    }

    CTape::DebugFlux cur;
    resp["tapePos"]    = pos;
    resp["fromIdx"]    = from;
    resp["total"]      = total;
    resp["currentAt"]  = (tape->GetFlux(pos, cur)) ? (uint64_t)cur.place : 0ULL;
    resp["pulses"]     = pulses;
    SendResponse(resp);
}

void DebugServer::HandleGetAsicState()
{
    GateArray* ga = emulation_->GetEngine()->GetVGA();
    Memory*    mem = emulation_->GetEngine()->GetMem();

    json resp;
    resp["isPlus"] = ga->plus_;

    // Sprite palette (16 colors, 0xFFRRGGBB — same encoding as ink_list_)
    json spritePalette = json::array();
    for (int i = 0; i < 16; i++)
        spritePalette.push_back(ga->sprite_ink_list_[i]);
    resp["spritePalette"] = spritePalette;

    // 16 sprites: position, zoom, visibility, pixel data
    json sprites = json::array();
    for (int i = 0; i < 16; i++) {
        Memory::TSpriteInfo* info = mem->GetSpriteInfo(i);
        unsigned char*       data = mem->GetSprite(i);

        json pixels = json::array();
        for (int p = 0; p < 256; p++)
            pixels.push_back(data[p] & 0xF);

        json spr;
        spr["x"]         = info->x;
        spr["y"]         = info->y;
        spr["zoomx"]     = info->zoomx;
        spr["zoomy"]     = info->zoomy;
        spr["displayed"] = info->displayed;
        spr["pixels"]    = pixels;
        sprites.push_back(spr);
    }
    resp["sprites"] = sprites;

    // ASIC control registers
    resp["pri"]  = mem->GetPRI();
    resp["splt"] = mem->GetSPLT();
    resp["ssa"]  = ga->GetSSA();
    resp["sscr"] = mem->GetSSCR();
    resp["ivr"]  = mem->GetIVR();
    resp["dcsr"] = mem->GetDCSR();

    // DMA channels (0-2)
    json dmaChannels = json::array();
    for (int c = 0; c < 3; c++) {
        DMA* dma = emulation_->GetEngine()->GetDMA(c);
        json ch;
        ch["sar"]          = mem->GetDMAAdress(c);
        ch["ppr"]          = mem->GetDMAPrescaler(c);
        ch["currentInstr"] = dma->curent_instr_;
        ch["paused"]       = (dma->dma_cycle_ == DMA::PAUSE);
        ch["interrupt"]    = dma->interrupt_on_;
        dmaChannels.push_back(ch);
    }
    resp["dma"] = dmaChannels;

    SendResponse(resp);
}

void DebugServer::HandleGetTrackRaw(const json& request)
{
    int drive = request.value("drive", 0);
    int side  = request.value("side",  0);
    int track = request.value("track", 0);

    json resp;
    if (!IsDriveInRange(drive) || side < 0 || track < 0) {
        resp["error"] = "Invalid drive/side/track";
        SendResponse(resp);
        return;
    }

    FDC* fdc = emulation_->GetEngine()->GetFDC();
    IDisk* disk = fdc->GetIDisk(drive);

    if (!disk || !fdc->IsDiskPresent(drive)) {
        resp["error"] = "No disk in drive";
        SendResponse(resp);
        return;
    }
    if (side  >= disk->GetNumberOfSide()   ||
        track >= (int)disk->GetNumberOfTracks(side)) {
        resp["error"] = "Invalid side/track";
        SendResponse(resp);
        return;
    }

    IDisk::MFMTrack* mfm = &disk->side_[side].tracks[track];
    unsigned int bitSize = mfm->size;
    if (!mfm->bitfield || bitSize == 0) {
        resp["error"] = "Track not loaded";
        SendResponse(resp);
        return;
    }

    // Pack bitfield: 8 raw chars (each 0/1) → 1 hex byte, MSB first
    static const char HEX[] = "0123456789ABCDEF";
    unsigned int byteSize = (bitSize + 7) / 8;
    std::string packed(byteSize * 2, '0');
    for (unsigned int b = 0; b < byteSize; b++) {
        unsigned char byte = 0;
        for (int bit = 0; bit < 8; bit++) {
            unsigned int idx = b * 8 + bit;
            if (idx < bitSize && mfm->bitfield[idx])
                byte |= (0x80u >> bit);
        }
        packed[b * 2]     = HEX[(byte >> 4) & 0xF];
        packed[b * 2 + 1] = HEX[ byte       & 0xF];
    }

    // Weak bits: XOR of revolutions 0 and 1 (copy-protection detection)
    bool hasWeak = (mfm->nb_revolutions >= 2 && mfm->revolution != nullptr);
    std::string weakPacked;
    if (hasWeak) {
        weakPacked.assign(byteSize * 2, '0');
        for (unsigned int b = 0; b < byteSize; b++) {
            unsigned char w = 0;
            for (int bit = 0; bit < 8; bit++) {
                unsigned int idx = b * 8 + bit;
                if (idx < bitSize && idx < mfm->revolution[0].size &&
                    idx < mfm->revolution[1].size) {
                    if (mfm->revolution[0].bitfield[idx] !=
                        mfm->revolution[1].bitfield[idx])
                        w |= (0x80u >> bit);
                }
            }
            weakPacked[b * 2]     = HEX[(w >> 4) & 0xF];
            weakPacked[b * 2 + 1] = HEX[ w       & 0xF];
        }
    }

    // Sector annotations with bit-level offsets
    IDisk::Track trackBuf;
    disk->GetTrackInfo(side, track, &trackBuf);
    json sectors = json::array();
    for (const auto& s : trackBuf.list_sector_) {
        json sec;
        sec["c"]          = s.c;
        sec["h"]          = s.h;
        sec["r"]          = s.r;
        sec["n"]          = s.n;
        sec["realSize"]   = s.real_size;
        sec["hdrCrc"]     = s.chrn_crc_ok;
        sec["dataCrc"]    = s.data_crc_ok;
        sec["deleted"]    = !!(s.status2 & 0x40);
        sec["idamOffset"] = s.idam_offset;      // bit offset of IDAM sync start
        sec["damOffset"]  = s.dam_offset;       // bit offset of DAM sync start
        sec["indexEnd"]   = s.index_end;        // bit offset of sector end
        sectors.push_back(sec);
    }

    resp["bits"]    = packed;
    resp["bitSize"] = bitSize;
    resp["nbRevs"]  = mfm->nb_revolutions;
    resp["sectors"] = sectors;
    if (hasWeak) resp["weakBits"] = weakPacked;
    SendResponse(resp);
}

///////////////////////////////////////////////////
// Peripherals

namespace
{
const char* kConnectorExpansion = "expansion";
const char* kConnectorPrinter = "printer";
const char* kConnectorJoystick = "joystick";
const char* kConnectorAux = "aux";

std::string StringField(const nlohmann::json& request, const char* key)
{
   auto it = request.find(key);
   return (it != request.end() && it->is_string()) ? it->get<std::string>() : std::string();
}
}

nlohmann::json DebugServer::DescribePeripherals()
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   json plugged;
   plugged[kConnectorExpansion] = board->GetExpansionChain();
   const std::string printer = board->GetPrinterDeviceId();
   plugged[kConnectorPrinter] = printer.empty() ? json(nullptr) : json(printer);
   json joysticks = json::array();
   for (int common = 0; common < 2; common++)
   {
      const std::string id = board->GetJoystickDeviceId(common);
      joysticks.push_back(id.empty() ? json(nullptr) : json(id));
   }
   plugged[kConnectorJoystick] = joysticks;
   const std::string aux = board->GetAuxDeviceId();
   plugged[kConnectorAux] = aux.empty() ? json(nullptr) : json(aux);

   json catalog;
   json expansion = json::array();
   for (IExpansionDevice* device : board->ExpansionCatalog())
      expansion.push_back(DescribeDevice(device, false));
   catalog[kConnectorExpansion] = expansion;
   json printers = json::array();
   for (IPrinterDevice* device : board->PrinterCatalog())
      printers.push_back(DescribeDevice(device, false));
   catalog[kConnectorPrinter] = printers;
   // Per common pin : COM1, COM2
   json joystick_catalog = json::array();
   for (int common = 0; common < 2; common++)
   {
      json devices = json::array();
      for (IJoystickDevice* device : board->JoystickCatalog(common))
         devices.push_back(DescribeDevice(device, false));
      joystick_catalog.push_back(devices);
   }
   catalog[kConnectorJoystick] = joystick_catalog;
   json aux_catalog = json::array();
   for (IAuxDevice* device : board->AuxCatalog())
      aux_catalog.push_back(DescribeDevice(device, false));
   catalog[kConnectorAux] = aux_catalog;

   return { {"plugged", plugged}, {"catalog", catalog}, {"auxPresent", emulation_->GetEngine()->IsPLUS()} };
}

json DebugServer::DescribeDevice(const IDevice* device, bool with_settings)
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   json machines = json::array();
   for (int type = 0; type < IDevice::kNbMachines; type++)
      if (device->WorksWith(type)) machines.push_back(IDevice::MachineName(type));
   json described = { {"id", device->Id()}, {"name", device->Name()}, {"description", device->Description()},
                      {"category", IDevice::CategoryName(device->GetCategory())}, {"machines", machines},
                      {"worksHere", board->WorksHere(device)} };
   if (!with_settings) return described;

   static const char* kTypes[] = { "bool", "integer", "choice", "file", "folder", "image" };
   json settings = json::array();
   const IDevice::Setting* declared = nullptr;
   const int count = device->Settings(&declared);
   for (int i = 0; i < count; i++)
   {
      const IDevice::Setting& setting = declared[i];
      json entry = { {"key", setting.key}, {"label", setting.label}, {"type", kTypes[static_cast<int>(setting.type)]},
                     {"value", device->GetSetting(setting.key)}, {"default", setting.default_value},
                     {"help", setting.help != nullptr ? setting.help : ""}, {"note", device->SettingNote(setting.key)} };
      if (setting.type == IDevice::Setting::Type::Integer)
      {
         entry["min"] = setting.min;
         entry["max"] = setting.max;
      }
      if (setting.type == IDevice::Setting::Type::Choice)
      {
         json choices = json::array();
         const std::string list = setting.choices != nullptr ? setting.choices : "";
         size_t start = 0;
         while (start < list.size())
         {
            size_t end = list.find('|', start);
            if (end == std::string::npos) end = list.size();
            if (end > start) choices.push_back(list.substr(start, end - start));
            start = end + 1;
         }
         entry["choices"] = choices;
      }
      if (setting.type == IDevice::Setting::Type::File || setting.type == IDevice::Setting::Type::Image)
         entry["filter"] = setting.filter != nullptr ? setting.filter : "";
      settings.push_back(entry);
   }
   described["settings"] = settings;
   json buttons = json::array();
   const IDevice::Button* declared_buttons = nullptr;
   const int nb_buttons = device->Buttons(&declared_buttons);
   for (int i = 0; i < nb_buttons; i++)
      buttons.push_back({ {"key", declared_buttons[i].key}, {"label", declared_buttons[i].label},
                          {"help", declared_buttons[i].help != nullptr ? declared_buttons[i].help : ""} });
   described["buttons"] = buttons;
   return described;
}

void DebugServer::HandlePressDeviceButton(const nlohmann::json& request)
{
   // {id, key} : a button the device declares (the HACK button of the M4 Board...), pressed by the emulation thread
   // before its next instructions (while paused : when it runs again)
   const std::string id = StringField(request, "id");
   const std::string key = StringField(request, "key");
   IDevice* device = emulation_->GetEngine()->GetMotherboard()->FindDevice(id);
   if (device == nullptr || device->FindButton(key) == nullptr)
      SendResponse({ {"error", "expected the id of a device and the key of one of its buttons"}, {"id", id}, {"key", key} });
   else if (!emulation_->GetEngine()->PressDeviceButton(id, key))
      SendResponse({ {"error", "button not taken"}, {"id", id}, {"key", key} });
   else
      SendResponse({ {"status", "ok"}, {"id", id}, {"key", key} });
}

void DebugServer::HandleSetDeviceSetting(const nlohmann::json& request)
{
   // {id, key, value} : value as a string ("1", "12", "MyRom.rom"), or a JSON boolean / integer
   const std::string id = StringField(request, "id");
   const std::string key = StringField(request, "key");
   auto value_it = request.find("value");
   std::string value;
   bool valid = value_it != request.end();
   if (valid && value_it->is_string()) value = value_it->get<std::string>();
   else if (valid && value_it->is_boolean()) value = value_it->get<bool>() ? "1" : "0";
   else if (valid && value_it->is_number_integer()) value = std::to_string(value_it->get<long long>());
   else valid = false;
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   IDevice* device = board->FindDevice(id);
   if (device == nullptr || key.empty() || !valid)
   {
      SendResponse({ {"error", "expected the id of a device, a key and a value"}, {"id", id} });
      return;
   }
   if (device->FindSetting(key) == nullptr)
   {
      SendResponse({ {"error", "unknown setting"}, {"id", id}, {"key", key} });
      return;
   }
   if (!emulation_->GetEngine()->SetDeviceSetting(id, key, value))
   {
      SendResponse({ {"error", "value not taken"}, {"id", id}, {"key", key}, {"value", value},
                     {"current", device->GetSetting(key)} });
      return;
   }
   SendResponse({ {"status", "ok"}, {"id", id}, {"key", key}, {"value", device->GetSetting(key)},
                  {"note", device->SettingNote(key)} });
}

void DebugServer::HandleListDevices()
{
   json resp = DescribePeripherals();
   resp["status"] = "ok";
   SendResponse(resp);
}

void DebugServer::HandleGetDevice(const nlohmann::json& request)
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   const std::string id = StringField(request, "id");
   json resp;
   resp["id"] = id;

   if (IExpansionDevice* device = board->FindExpansionDevice(id))
   {
      resp["name"] = device->Name();
      resp["connector"] = kConnectorExpansion;
      resp["plugged"] = board->GetExpansionPort()->IsPlugged(device);
      if (device == board->GetMultiface())
      {
         resp["pagedIn"] = board->GetMultiface()->IsPagedIn();
         resp["stopPending"] = board->GetMultiface()->IsStopPending();
      }
      else if (device == board->GetRomBoard())
      {
         RomBoard* roms = board->GetRomBoard();
         resp["latch"] = roms->Latch();
         json sockets = json::array();
         for (int socket = 0; socket < RomBoard::kNbSockets; socket++)
         {
            if (!roms->IsFilled(socket)) continue;
            sockets.push_back({ {"socket", socket}, {"file", roms->Source(socket)}, {"name", roms->RomName(socket)} });
         }
         resp["sockets"] = sockets;
      }
      else if (device == board->GetMagnumPhaser())
      {
         resp["aimX"] = board->GetMagnumPhaser()->AimX();
         resp["aimY"] = board->GetMagnumPhaser()->AimY();
      }
      else if (device == board->GetLightPen())
      {
         // Point of the monitor it is held against (-1 : none), and what the CRTC latched
         resp["aimX"] = board->GetLightPen()->AimX();
         resp["aimY"] = board->GetLightPen()->AimY();
         CRTC* crtc = emulation_->GetEngine()->GetCRTC();
         resp["r16"] = crtc->registers_list_[16];
         resp["r17"] = crtc->registers_list_[17];
      }
   }
   else if (IPrinterDevice* printer = board->FindPrinterDevice(id))
   {
      resp["name"] = printer->Name();
      resp["connector"] = kConnectorPrinter;
      resp["plugged"] = (board->GetPrinterPort()->Device() == printer);
      resp["latch"] = board->GetPrinterPort()->Latch();
      resp["busy"] = board->GetPrinterPort()->Busy();
      if (printer == board->GetDmp2000())
      {
         Dmp2000* dmp = board->GetDmp2000();
         resp["autoLineFeed"] = dmp->AutoLineFeed();
         resp["headX"] = dmp->HeadX();
         resp["headY"] = dmp->HeadY();
         resp["pages"] = dmp->Pages().size();
         resp["text"] = dmp->Text();
      }
      else if (printer == board->GetDigiblaster())
      {
         resp["dac"] = board->GetDigiblaster()->Dac();
      }
   }
   else if (IAuxDevice* aux_device = board->FindAuxDevice(id))
   {
      resp["name"] = aux_device->Name();
      resp["connector"] = kConnectorAux;
      resp["plugged"] = (board->GetAuxPort()->Device() == aux_device);
      resp["socketPresent"] = board->GetAuxPort()->IsPresent();
      if (aux_device == board->GetTrojanPhazer())
      {
         resp["aimX"] = board->GetTrojanPhazer()->AimX();
         resp["aimY"] = board->GetTrojanPhazer()->AimY();
      }
   }
   else if (board->FindJoystickDevice(id, 0) != nullptr || board->FindJoystickDevice(id, 1) != nullptr)
   {
      IJoystickDevice* named = board->FindJoystickDevice(id, 0) != nullptr ? board->FindJoystickDevice(id, 0)
                                                                          : board->FindJoystickDevice(id, 1);
      resp["name"] = named->Name();
      resp["connector"] = kConnectorJoystick;
      // The common pins this kind of device can use, and what is on them now
      json commons = json::array();
      for (int common = 0; common < 2; common++)
      {
         IJoystickDevice* device = board->GetJoystickPort()->Device(common);
         const bool plugged = device != nullptr && id == device->Id();
         commons.push_back({ {"plugged", plugged}, {"switches", plugged ? device->Switches() : 0} });
      }
      resp["commons"] = commons;
      if (named == board->GetWestPhaser() || named == board->GetGunstick())
      {
         JoystickLightGun* gun = static_cast<JoystickLightGun*>(named);
         resp["aimX"] = gun->AimX();
         resp["aimY"] = gun->AimY();
         resp["flashes"] = gun->Flashes();
      }
      if (named == board->GetAmxMouse())
      {
         resp["pendingX"] = board->GetAmxMouse()->PendingX();
         resp["pendingY"] = board->GetAmxMouse()->PendingY();
      }
   }
   else
   {
      SendResponse({ {"error", "unknown device"}, {"id", id} });
      return;
   }
   // What the device declares, and its settings
   const json described = DescribeDevice(board->FindDevice(id), true);
   for (const auto& item : described.items())
      resp[item.key()] = item.value();
   resp["status"] = "ok";
   SendResponse(resp);
}

void DebugServer::HandlePlugDevice(const nlohmann::json& request)
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   const std::string connector = StringField(request, "connector");
   const std::string id = StringField(request, "id");
   bool ok = false;

   if (connector == kConnectorExpansion)
   {
      std::vector<std::string> chain = board->GetExpansionChain();
      if (board->FindExpansionDevice(id) != nullptr && std::find(chain.begin(), chain.end(), id) == chain.end())
      {
         // At the end of the chain, or at 'position'
         size_t position = chain.size();
         auto it = request.find("position");
         if (it != request.end() && it->is_number_unsigned())
            position = std::min<size_t>(it->get<size_t>(), chain.size());
         chain.insert(chain.begin() + position, id);
         ok = board->SetExpansionChain(chain);
      }
   }
   else if (connector == kConnectorPrinter)
   {
      ok = board->FindPrinterDevice(id) != nullptr && board->SetPrinterDevice(id);
   }
   else if (connector == kConnectorJoystick)
   {
      auto it = request.find("common");
      const int common = (it != request.end() && it->is_number_integer()) ? it->get<int>() : 0;
      ok = (common == 0 || common == 1) && board->FindJoystickDevice(id, common) != nullptr
         && board->SetJoystickDevice(common, id);
   }
   else if (connector == kConnectorAux)
   {
      // False on a machine without the socket (not a Plus)
      ok = board->FindAuxDevice(id) != nullptr && board->SetAuxDevice(id);
   }

   if (!ok)
   {
      SendResponse({ {"error", "cannot plug this device"}, {"connector", connector}, {"id", id} });
      return;
   }
   json resp = DescribePeripherals();
   resp["status"] = "ok";
   SendResponse(resp);
}

void DebugServer::HandleUnplugDevice(const nlohmann::json& request)
{
   Motherboard* board = emulation_->GetEngine()->GetMotherboard();
   const std::string connector = StringField(request, "connector");
   bool ok = false;

   if (connector == kConnectorExpansion)
   {
      const std::string id = StringField(request, "id");
      std::vector<std::string> chain = board->GetExpansionChain();
      auto it = std::find(chain.begin(), chain.end(), id);
      if (it != chain.end())
      {
         chain.erase(it);
         ok = board->SetExpansionChain(chain);
      }
   }
   else if (connector == kConnectorPrinter)
   {
      ok = board->SetPrinterDevice("");
   }
   else if (connector == kConnectorJoystick)
   {
      auto it = request.find("common");
      const int common = (it != request.end() && it->is_number_integer()) ? it->get<int>() : 0;
      ok = (common == 0 || common == 1) && board->SetJoystickDevice(common, "");
   }
   else if (connector == kConnectorAux)
   {
      ok = board->SetAuxDevice("");
   }

   if (!ok)
   {
      SendResponse({ {"error", "nothing to unplug"}, {"connector", connector} });
      return;
   }
   json resp = DescribePeripherals();
   resp["status"] = "ok";
   SendResponse(resp);
}

void DebugServer::HandleSavePrinterOutput(const nlohmann::json& request)
{
   Dmp2000* dmp = emulation_->GetEngine()->GetMotherboard()->GetDmp2000();
   const std::string format = StringField(request, "format");
   const std::string path = StringField(request, "path");
   if (path.empty() || (format != "text" && format != "pdf"))
   {
      SendResponse({ {"error", "expected a path and a format (text or pdf)"} });
      return;
   }
   const std::string content = (format == "pdf") ? dmp->Pdf() : dmp->Text();
   std::ofstream file(path, std::ios::binary);
   file.write(content.data(), static_cast<std::streamsize>(content.size()));
   if (!file)
   {
      SendResponse({ {"error", "cannot write the file"}, {"path", path} });
      return;
   }
   SendResponse({ {"status", "ok"}, {"bytes", content.size()} });
}
