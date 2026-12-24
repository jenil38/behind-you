#include "audio/output.hpp"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
// After windows.h:
#include <audioclient.h>
#include <mmdeviceapi.h>
#include <avrt.h>

#include <chrono>
#include <memory>
#include <string>

namespace audio {
namespace {

template <typename T>
struct Release {
    void operator()(T* object) const { object->Release(); }
};
template <typename T>
using Com = std::unique_ptr<T, Release<T>>;

// Plays until told to stop or until the device goes away.
void play_on_default_device(const std::stop_token& stop, Mixer& mixer, HANDLE wake) {
    IMMDeviceEnumerator* found = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&found)))) return;
    const Com<IMMDeviceEnumerator> devices(found);
    IMMDevice* chosen = nullptr;
    if (FAILED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &chosen))) return;
    const Com<IMMDevice> device(chosen);
    LPWSTR name = nullptr;
    if (FAILED(device->GetId(&name))) return;
    const std::wstring id = name;
    CoTaskMemFree(name);

    IAudioClient* opened = nullptr;
    if (FAILED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&opened)))) return;
    const Com<IAudioClient> client(opened);
    WAVEFORMATEX format{};
    format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
    format.nChannels = 2;
    format.nSamplesPerSec = sample_rate;
    format.wBitsPerSample = 32;
    format.nBlockAlign = 8;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
    constexpr REFERENCE_TIME buffered = 300'000;  // 30 ms, in units of 100 ns
    // Windows converts if the device wants something else.
    constexpr DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    if (FAILED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, buffered, 0, &format, nullptr))) return;
    if (FAILED(client->SetEventHandle(wake))) return;
    UINT32 size = 0;
    IAudioRenderClient* writer = nullptr;
    if (FAILED(client->GetBufferSize(&size)) || FAILED(client->GetService(IID_PPV_ARGS(&writer)))) return;
    const Com<IAudioRenderClient> render(writer);
    if (FAILED(client->Start())) return;

    auto next_check = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while (!stop.stop_requested()) {
        WaitForSingleObject(wake, 200);
        UINT32 waiting = 0;
        if (FAILED(client->GetCurrentPadding(&waiting))) return;
        const UINT32 room = size - waiting;
        if (room > 0) {
            BYTE* data = nullptr;
            if (FAILED(render->GetBuffer(room, &data))) return;
            mixer.mix({reinterpret_cast<float*>(data), static_cast<std::size_t>(room) * 2});
            if (FAILED(render->ReleaseBuffer(room, 0))) return;
        }
        if (std::chrono::steady_clock::now() > next_check) {
            next_check += std::chrono::seconds(2);
            IMMDevice* now = nullptr;
            if (SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &now))) {
                const Com<IMMDevice> current(now);
                LPWSTR other = nullptr;
                if (SUCCEEDED(current->GetId(&other))) {
                    const bool same = id == other;
                    CoTaskMemFree(other);
                    if (!same) break;
                }
            }
        }
    }
    client->Stop();
}

}  // namespace

Output::Output(Mixer& mixer)
    : thread_([&mixer](const std::stop_token& stop) {
          if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) {
              return;
          }
          DWORD index = 0;
          const HANDLE important = AvSetMmThreadCharacteristicsW(L"Games", &index);
          const HANDLE wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
          while (!stop.stop_requested()) {
              play_on_default_device(stop, mixer, wake);
              for (int i = 0; i < 10 && !stop.stop_requested(); ++i) {
                  std::this_thread::sleep_for(std::chrono::milliseconds(100));
              }
          }
          CloseHandle(wake);
          if (important) {
              AvRevertMmThreadCharacteristics(important);
          }
          CoUninitialize();
      }) {}

}  // namespace audio
