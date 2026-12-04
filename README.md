# HINAM

**Honestly, I'am Not Me** — a small local message editor built with C++20,
Dear ImGui and DirectX 11. Windows 10/11 x64.

Write a message, let a local LLM select a tone, and compare the original with
the rewrite. Automatic, neutral, friendly, brief and formal modes are available.
Optional generalization removes unnecessary personal clues while asking the
model to preserve essential facts. The UI is in Russian; code comments,
developer diagnostics and contributor documentation are in English.

[Русская инструкция](README.ru.md)

## Run

Download a Windows build from the repository's **Actions → Windows GCC build →
Artifacts**, or compile below. Extract the entire package and run `HINAM.exe`.

Open **Локальная модель** and choose an installation button:

- **DeepSeek R1 8B**: approximately 5 GB of model weights, recommended 16 GB+ RAM.
- **Qwen3 1.7B**: approximately 1.4 GB of weights, a lighter testing option.

The separate Ollama runtime can add more than 1 GB. Installation downloads
the official portable Windows runtime and model weights. It does not require
administrator privileges. Progress is displayed in the app. An existing local
Ollama service is reused. First generation may take minutes, especially on CPU.

**The executable contains the editor and client, not model weights or an embedded
inference engine.** It connects to Ollama on `127.0.0.1:11434`. Without an installed
model the UI still opens, but rewriting stays disabled. A downloaded portable
runtime is started automatically on later launches. On this version, GPU
acceleration depends on the official Ollama package and hardware support;
CPU fallback is possible.

If you already have Ollama:

```sh
ollama serve
ollama pull deepseek-r1:8b
```

`ollama run deepseek-r1:8b` is also valid for a terminal chat; HINAM uses the
HTTP chat API instead. Press **Проверить подключение** after installation.

## Build with GCC

Install MSYS2, then run in its **MINGW64** terminal:

```sh
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
cmake --preset gcc-release
cmake --build --preset gcc-release --parallel
ctest --preset gcc-release
cmake --install build/gcc-release --prefix app
./app/HINAM.exe
```

Alternatively, add `C:\msys64\mingw64\bin` to PATH and run `build.cmd` from
Command Prompt. The actual C++ compiler is **GCC (`g++`)**. No PowerShell build
script is used. PowerShell is only used by the optional model installer.

ImGui and JSON are vendored; compilation needs no dependency download. MinGW
runtime libraries are statically linked. Segoe UI and DirectX 11 come from Windows.

## Testing

Core tests cover UTF-8 transport, settings, structured output parsing, invalid
responses and length limits. A deterministic local HTTP fixture checks the
transport, redirects, error handling and cancellation. It is not a model and
is never used as a fallback in the app.

```sh
python tests/mock_server.py --port 11435
# In another terminal:
build/gcc-release/hinam_tests.exe 11435
# Optional UI test against the deterministic fixture:
app/HINAM.exe --port 11435
```

GitHub Actions builds the application with GCC, runs both test sets and uploads
the Windows package. The workflow does not download or test a real LLM.

## Privacy and limitations

The app sends messages only to loopback, bypasses proxies and refuses redirects.
It has no telemetry, chat history, message files or automatic integration with
Telegram. Clipboard copying is explicit. Installation needs internet access;
normal editing after installation uses a local model.

The application does not save message text. It cannot control logging, memory,
crash dumps or other behavior of a separately installed inference service.
Installer status contains download progress only. Portable models are stored
under `runtime/models` beside the executable; an existing service keeps its own
model storage. The Ollama service may remain running after HINAM closes. You may
stop it from Task Manager when no application needs it.

Rewriting cannot guarantee anonymity or prevent identification through a profile,
timestamps, media, metadata, repeated stories or context across accounts.
Models can alter facts or fail to follow editing instructions: review the result
before sending it. No anonymity score is shown because it would be misleading.

## Repository layout

```text
src/                 ImGui UI, local HTTP client and editing prompt
tests/               Core tests and local protocol fixture
scripts/             Optional portable Ollama/model installer
third_party/         Pinned ImGui and nlohmann/json source + licenses
.github/workflows/   Windows GCC build and test workflow
build.cmd            Command Prompt build helper
CMakePresets.json    GCC/Ninja configuration
```

MIT license for HINAM. See [THIRD_PARTY.md](THIRD_PARTY.md) for dependency notices.
