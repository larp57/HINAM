# Third-party components

Vendored source dependencies:

| Component | Version | License | Source |
| --- | --- | --- | --- |
| Dear ImGui | v1.91.9b, f5befd2d29e66809cd1110a152e375a7f1981f06 | MIT | https://github.com/ocornut/imgui |
| nlohmann/json | v3.12.0, 55f93686c01528224f448c19128836e7df245f72 | MIT | https://github.com/nlohmann/json |

License files accompany the vendored code in `third_party/`. The Windows
executable uses statically linked GCC runtime libraries and MinGW-w64 runtime;
their relevant license notices are included in binary packages under `licenses/`.
System fonts (Segoe UI) and DirectX are loaded from Windows and are not redistributed.

Ollama and model weights are optional, separate downloads and are not bundled
in this repository. The setup script downloads the latest official portable
Windows release from https://github.com/ollama/ollama and verifies its SHA-256
when the release supplies a digest. Ollama uses the MIT license. Model use is
subject to the selected model's own terms; consult the model library:

- https://ollama.com/library/deepseek-r1
- https://ollama.com/library/qwen3
