# HINAM

**Honestly, I'am Not Me.** A local message editor for Windows, built with C++20 and Dear ImGui. Paste a message, pick a tone or let the model choose one, then copy the result. Ollama handles inference.

[На русском](README.ru.md)

![HINAM](docs/preview.png)

## Getting started

Install Ollama with your setup package, then run `HINAM.exe`. Under **Локальная модель**, download DeepSeek R1 8B or Qwen3 1.7B. HINAM downloads weights directly through the local Ollama API; no PowerShell script is required. An existing service is reused. If needed, HINAM starts `ollama.exe` from its own directory, `runtime/`, PATH or the default per-user installation folder.

| Model | Download | Memory |
| --- | --- | --- |
| DeepSeek R1 8B | ~5 GB | 16 GB+ RAM recommended |
| Qwen3 1.7B | ~1.4 GB | Lighter option for testing |

Ollama installation is handled by your setup package. Model weights are downloaded separately from the app. Downloading weights needs internet access; editing runs locally afterward. CPU inference can be slow. The UI stays responsive during a download and supports cancellation; keep HINAM open until the download finishes.

With Ollama already installed:

```sh
ollama serve
ollama pull deepseek-r1:8b
```

HINAM connects to `127.0.0.1:11434`. Click **Проверить подключение** to refresh the model list. Successful downloads refresh the list automatically.

## Build

Requires Windows 10/11 x64, GCC, CMake 3.24+ and Ninja. In an MSYS2 MINGW64 terminal:

```sh
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja
cmake --preset gcc-release
cmake --build --preset gcc-release --parallel
ctest --preset gcc-release
cmake --install build/gcc-release --prefix app
```

Or run `build.cmd` from Command Prompt with `C:\msys64\mingw64\bin` on PATH. The executable will be in `app/`.

ImGui and nlohmann/json are vendored. GCC runtime libraries are linked statically. GitHub Actions builds and uploads a Windows package under **Actions → Windows GCC build → Artifacts**.

## Tests

`ctest --preset gcc-release` runs the core and layout tests. For HTTP integration tests, start the mock service in one terminal:

```sh
python tests/mock_server.py --port 11435
```

Then run:

```sh
build/gcc-release/hinam_tests.exe 11435
```

These tests cover the client protocol, not model quality. `app/HINAM.exe --port 11435` opens the UI against the same mock service.

To export a UI preview:

```sh
app/HINAM.exe --preview preview.png
```

Preview mode uses sample text and does not call a model.

## Notes

The app sends text to the local Ollama service and does not save messages. Installed Ollama keeps its normal model storage. A bundled portable executable uses `runtime/models`, unless `OLLAMA_MODELS` is already set by the setup package. An existing service keeps its own storage. Ollama can remain running after the editor closes.

Check rewrites before sending them: a model can change facts. Editing text does not hide your profile, timestamps or conversation history, and cannot guarantee anonymity.

MIT license. Dependency notices are in [THIRD_PARTY.md](THIRD_PARTY.md).
