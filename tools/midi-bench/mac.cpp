#include <CoreFoundation/CoreFoundation.h>
#include <CoreMIDI/CoreMIDI.h>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include "summary.hpp"

namespace {
using namespace bench;
using namespace std::chrono_literals;

[[noreturn]] void fail(const std::string& msg) {
  std::cerr << msg << '\n';
  std::exit(1);
}
void check(OSStatus err, const char* where) {
  if (err) fail(std::string(where) + ": OSStatus " + std::to_string(err));
}

std::string name(MIDIObjectRef obj, CFStringRef property, OSStatus& status) {
  CFStringRef ref = nullptr;
  if (!obj) return {};
  status = MIDIObjectGetStringProperty(obj, property, &ref);
  if (status || !ref) return {};
  char text[512]{};
  const bool ok = CFStringGetCString(ref, text, sizeof(text), kCFStringEncodingUTF8);
  CFRelease(ref);
  return ok ? text : "";
}

struct Ports { MIDIEndpointRef src{}, dst{}; };
Ports findPorts(bool list) {
  const char* filter = std::getenv("ADA_MIDI_NAME");
  const std::string match = filter && *filter ? filter : "ADA";
  Ports ports;
  MIDIEntityRef entities[2]{};
  for (int i = 0; i < 2; ++i) {
    auto& chosen = i == 0 ? ports.src : ports.dst;
    const auto count = i == 0 ? MIDIGetNumberOfSources() : MIDIGetNumberOfDestinations();
    for (ItemCount j = 0; j < count; ++j) {
      auto ep = i == 0 ? MIDIGetSource(j) : MIDIGetDestination(j);
      MIDIEntityRef entity{};
      MIDIDeviceRef device{};
      const auto entityStatus = MIDIEndpointGetEntity(ep, &entity);
      OSStatus deviceStatus{};
      if (!entityStatus && entity)
        deviceStatus = MIDIEntityGetDevice(entity, &device);
      SInt32 offline{};
      MIDIObjectGetIntegerProperty(ep, kMIDIPropertyOffline, &offline);
      OSStatus displayStatus{}, nameStatus{}, deviceNameStatus{};
      auto endpointName = name(ep, kMIDIPropertyDisplayName, displayStatus);
      if (endpointName.empty()) endpointName = name(ep, kMIDIPropertyName, nameStatus);
      const auto deviceName = name(device, kMIDIPropertyName, deviceNameStatus);
      const auto label = endpointName + " / " + deviceName;
      if (list) {
        std::cout << (i == 0 ? "IN  " : "OUT ") << j << "  "
                  << (endpointName.empty() ? "<unnamed>" : endpointName) << " / "
                  << (deviceName.empty() ? "-" : deviceName)
                  << (offline ? " [offline]" : "")
                  << "  [ep=" << ep << " entity=" << entity << " device=" << device << "]";
        if (endpointName.empty() || !device || deviceName.empty()) {
          std::cout << "  OSStatus: display=" << displayStatus;
          if (endpointName.empty()) std::cout << " name=" << nameStatus;
          std::cout << " entity=" << entityStatus;
          if (entity) std::cout << " device=" << deviceStatus;
          if (device) std::cout << " deviceName=" << deviceNameStatus;
        }
        std::cout << '\n';
      }
      if (list || offline || !device || label.find(match) == std::string::npos) continue;
      if (chosen) fail("Mehrere Treffer. ADA_MIDI_NAME genauer setzen.");
      chosen = ep;
      entities[i] = entity;
      std::cout << (i == 0 ? "IN  " : "OUT ") << label << '\n';
    }
  }
  if (!list && (!ports.src || !ports.dst || entities[0] != entities[1]))
    fail("Kein eindeutiges USB-MIDI-Paar. Erst 'list' ausführen und ADA_MIDI_NAME prüfen.");
  return ports;
}

MIDIPortRef output{};
MIDIEndpointRef dest{};
std::atomic<int> waiting{-1}, result{-1};
std::atomic<bool> echo{false};
Decoder decoder;

OSStatus send(Byte status, Byte a, Byte b) {
  MIDIEventList list{};
  auto* p = MIDIEventListInit(&list, kMIDIProtocol_1_0);
  const UInt32 word = 0x20000000u | (UInt32(status) << 16) | (UInt32(a) << 8) | b;
  if (!MIDIEventListAdd(&list, sizeof(list), p, 0, 1, &word)) return -1;
  return MIDISendEventList(output, dest, &list);
}

void receive(const MIDIEventList* list) {
  static constexpr int lengths[16] = {1,1,1,2,2,4,1,1,2,2,2,3,3,4,4,4};
  const MIDIEventPacket* packet = list->packet;
  for (UInt32 i = 0; i < list->numPackets; ++i) {
    for (UInt32 j = 0; j < packet->wordCount; ) {
      const auto word = packet->words[j];
      const auto kind = word >> 28;
      j += lengths[kind];
      if (kind != 2) continue;
      const Byte status = (word >> 16) & 255;
      const Byte a = (word >> 8) & 127, b = word & 127;
      const int token = waiting.load();
      if (token < 0) continue;
      if (status == kTrigger && b && a == trigger(token) && echo.exchange(false)) {
        if (send(status, a, b)) result.store(-2);
      } else if (status == kControl && decoder.feed(a, b, token)) {
        result.store(decoder.value);
      }
    }
    packet = MIDIEventPacketNext(packet);
  }
}

int request(Byte code, Byte token) {
  result.store(-1);
  echo.store(code == kEcho);
  waiting.store(token);
  check(send(kControl, code, token), "MIDI send");
  const auto until = std::chrono::steady_clock::now() + 2s;
  while (result.load() == -1 && std::chrono::steady_clock::now() < until)
    std::this_thread::sleep_for(1ms);
  waiting.store(-1);
  if (result.load() < 0)
    fail("Kein vollständiger S3-Bericht oder Echo-Fehler. Firmware, USB und Routing prüfen.");
  return result.load();
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 2 || argc > 4)
    fail("bench list | learn1 | learn2 | A|B|C128|C256|C512 [count] [csv]");
  const std::string mode = argv[1];
  const bool learn = mode == "learn1" || mode == "learn2";
  if (mode != "list" && !learn && mode != "A" && mode != "B" &&
      mode != "C128" && mode != "C256" && mode != "C512") fail("Unbekannter Modus.");
  MIDIClientRef client{};
  check(MIDIClientCreate(CFSTR("ADA RTT"), nullptr, nullptr, &client), "client");
  const auto ports = findPorts(mode == "list");
  if (mode == "list") {
    MIDIClientDispose(client);
    return 0;
  }
  MIDIPortRef input{};
  dest = ports.dst;
  check(MIDIOutputPortCreate(client, CFSTR("output"), &output), "output");
  check(MIDIInputPortCreateWithProtocol(client, CFSTR("input"), kMIDIProtocol_1_0,
    &input, ^(const MIDIEventList* list, void*) { receive(list); }), "input");
  check(MIDIPortConnectSource(input, ports.src, nullptr), "connect");
  std::this_thread::sleep_for(150ms);
  if (learn) {
    const Byte token = mode == "learn1" ? 0 : 1;
    // Do not ping during MIDI learn. Other CCs would interfere with mapping.
    check(send(kControl, kLearn, token), "learn");
    std::this_thread::sleep_for(400ms);
    std::cout << "In Live Zuordnung prüfen: Kanal 16, Note " << int(trigger(token)) << '\n';
    return 0;
  }

  char* end = nullptr;
  const long n = argc >= 3 ? std::strtol(argv[2], &end, 10) : 500;
  if (n < 1 || n > 10000 || (end && *end)) fail("Count: 1..10000");
  if (request(kPing, 127) != kReady) fail("Falsche Firmware.");
  const auto code = mode == "A" ? kEcho : mode == "B" ? kThrough : kClip;
  std::string path = argc == 4 ? argv[3] : "ada-" + mode + "-" +
    std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".csv";
  if (std::ifstream(path).good()) fail("CSV existiert bereits.");
  std::ofstream csv(path);
  if (!csv) fail("CSV konnte nicht angelegt werden.");
  csv << "mode,phase,index,token,trigger_note,expected_note,gap_ms,status,rtt_us\n";
  std::cout << path << "\n10 warm-ups + " << n << " samples. Timeout 500 ms.\n" << std::flush;
  std::mt19937 rng{42};
  std::uniform_int_distribution<int> gap{175, 275};
  std::vector<int> values;
  int consecutive = 0;
  for (int i = -10; i < n; ++i) {
    const int delay = gap(rng);
    std::this_thread::sleep_for(std::chrono::milliseconds{delay});
    const Byte token = (i + 10) % 128;
    const int us = request(code, token);
    csv << mode << ',' << (i < 0 ? "warmup" : "sample") << ',' << i << ','
        << int(token) << ',' << int(trigger(token)) << ',' << int(Probe{code, token}.note())
        << ',' << delay << ',' << outcome(us) << ',';
    if (us < kTimeout) csv << us;
    csv << std::endl;
    if (!csv) fail("Schreibfehler CSV.");
    if (us >= kTimeout) {
      std::cerr << "Index " << i << ": " << outcome(us) << '\n';
      if (us != kTimeout || i < 0 || ++consecutive >= 3)
        fail("Lauf gestoppt. Mapping und Routing prüfen. Kein automatischer Retry.");
      std::this_thread::sleep_for(500ms);
    } else {
      consecutive = 0;
      if (i >= 0) values.push_back(us);
    }
    if (i >= 0 && (i + 1) % 100 == 0) std::cout << i + 1 << "/" << n << std::endl;
  }
  summary(values, n);
  MIDIPortDisconnectSource(input, ports.src);
  MIDIClientDispose(client);
  return values.size() == static_cast<std::size_t>(n) ? 0 : 2;
}
