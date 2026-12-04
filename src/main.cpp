#include "core.hpp"
#include "http.hpp"
#include "model.hpp"
#include "layout.hpp"
#include "preview.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_stdlib.h"
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <mutex>
#include <thread>
#include <map>

namespace fs = std::filesystem;
using namespace hinam;
static ID3D11Device* device = nullptr;
static ID3D11DeviceContext* context = nullptr;
static IDXGISwapChain* swapchain = nullptr;
static ID3D11RenderTargetView* target = nullptr;
static UINT resizeWidth = 0, resizeHeight = 0;
static ImFont *bodyFont = nullptr, *titleFont = nullptr, *smallFont = nullptr;
static float scale = 1.0f;
static void destroy_target() { if (target) { target->Release(); target = nullptr; } }
static bool create_target() {
    ID3D11Texture2D* backbuffer = nullptr;
    if (FAILED(swapchain->GetBuffer(0, IID_PPV_ARGS(&backbuffer)))) return false;
    const auto hr = device->CreateRenderTargetView(backbuffer, nullptr, &target);
    backbuffer->Release();
    return SUCCEEDED(hr);
}
static void cleanup_d3d() {
    destroy_target();
    if (swapchain) { swapchain->Release(); swapchain = nullptr; }
    if (context) { context->Release(); context = nullptr; }
    if (device) { device->Release(); device = nullptr; }
}
static bool create_d3d(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL obtained;
    auto hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, 2, D3D11_SDK_VERSION, &desc, &swapchain, &device, &obtained, &context);
    if (hr == DXGI_ERROR_UNSUPPORTED)
        hr = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0,
            levels, 2, D3D11_SDK_VERSION, &desc, &swapchain, &device, &obtained, &context);
    return SUCCEEDED(hr) && create_target();
}
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
static LRESULT WINAPI window_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp)) return TRUE;
    switch (msg) {
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED) { resizeWidth = LOWORD(lp); resizeHeight = HIWORD(lp); }
        return 0;
    case WM_SYSCOMMAND: if ((wp & 0xfff0) == SC_KEYMENU) return 0; break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {static_cast<LONG>(780 * scale), static_cast<LONG>(640 * scale)};
        return 0;
    case WM_DPICHANGED: {
        const auto* rect = reinterpret_cast<RECT*>(lp);
        SetWindowPos(hwnd, nullptr, rect->left, rect->top, rect->right - rect->left,
                     rect->bottom - rect->top, SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}
static fs::path executable_dir() {
    wchar_t path[32768];
    const auto count = GetModuleFileNameW(nullptr, path, 32768);
    return fs::path(std::wstring(path, count)).parent_path();
}
static bool start_local_ollama(const fs::path& root) {
    fs::path exe;
    bool portable = false;
    for (const auto& candidate : {root / "ollama.exe", root / "runtime" / "ollama.exe"}) {
        if (fs::is_regular_file(candidate)) { exe = candidate; portable = true; break; }
    }
    wchar_t found[32768];
    if (exe.empty()) {
        const DWORD count = SearchPathW(nullptr, L"ollama.exe", nullptr, 32768, found, nullptr);
        if (count && count < 32768) exe = std::wstring(found, count);
    }
    if (exe.empty()) {
        const DWORD count = GetEnvironmentVariableW(L"LOCALAPPDATA", found, 32768);
        if (count && count < 32768) {
            const auto installed = fs::path(std::wstring(found, count)) / "Programs" / "Ollama" / "ollama.exe";
            if (fs::is_regular_file(installed)) exe = installed;
        }
    }
    if (exe.empty()) return false;
    struct EnvironmentOrder {
        bool operator()(const std::wstring& a, const std::wstring& b) const { return _wcsicmp(a.c_str(), b.c_str()) < 0; }
    };
    std::map<std::wstring, std::wstring, EnvironmentOrder> env;
    auto environment = GetEnvironmentStringsW();
    if (!environment) return false;
    for (auto p = environment; *p; p += wcslen(p) + 1) {
        std::wstring item(p);
        const auto pos = item.find(L'=', item.starts_with(L'=') ? 1 : 0);
        if (pos != std::wstring::npos) env[item.substr(0, pos)] = item.substr(pos + 1);
    }
    FreeEnvironmentStringsW(environment);
    env[L"OLLAMA_HOST"] = L"127.0.0.1:11434";
    env[L"OLLAMA_NO_CLOUD"] = L"1";
    // Installed Ollama keeps its normal storage and any setup-provided setting.
    if (portable && !env.contains(L"OLLAMA_MODELS"))
        env[L"OLLAMA_MODELS"] = (root / "runtime" / "models").wstring();
    std::vector<wchar_t> block;
    for (const auto& [name, value] : env) {
        const auto line = name + L"=" + value;
        block.insert(block.end(), line.begin(), line.end()); block.push_back(0);
    }
    block.push_back(0);
    auto command = L"\"" + exe.wstring() + L"\" serve";
    STARTUPINFOW startup{}; startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, block.data(), root.c_str(), &startup, &process)) {
        CloseHandle(process.hThread); CloseHandle(process.hProcess);
        return true;
    }
    return false;
}
enum class Job { None, Check, Rewrite, Pull };
struct AppState {
    std::string input, output, error, model = "deepseek-r1:8b";
    RewriteOptions options;
    RewriteResult result;
    std::vector<std::string> models;
    bool connected = false, stale = false;
    std::atomic<bool> running{false}, done{false};
    Job job = Job::None;
    std::thread worker;
    std::shared_ptr<LocalHttp> http;
    std::mutex mutex;
    RewriteResult pendingResult;
    std::vector<std::string> pendingModels;
    std::string pendingError;
    std::chrono::steady_clock::time_point started{}, copied{};
    std::string setupStatus;
    fs::path root;
    unsigned short port = 11434;
    bool preview = false;
    bool detailsOpen = false;
    bool modelSettingsOpen = true;
    ~AppState() {
        if (http) http->cancel();
        if (worker.joinable()) worker.join();
    }
    void begin(Job newJob) {
        if (running) return;
        if (worker.joinable()) worker.join();
        error.clear(); pendingError.clear();
        pendingModels.clear(); pendingResult = {};
        job = newJob; running = true; done = false;
        started = std::chrono::steady_clock::now();
        http = std::make_shared<LocalHttp>();
        const auto transport = http;
        const auto text = input;
        const auto selectedModel = model;
        const auto settings = options;
        const auto selectedPort = port;
        const auto appRoot = root;
        worker = std::thread([this, transport, text, selectedModel, settings, selectedPort, appRoot, newJob] {
            try {
                if (newJob == Job::Check || newJob == Job::Pull) {
                    std::string inventory;
                    try { inventory = transport->request(selectedPort, L"/api/tags"); }
                    catch (const std::exception&) {
                        if (transport->cancelled() || selectedPort != 11434 || !start_local_ollama(appRoot)) throw;
                        // Give a newly started service time to bind its local port.
                        for (int attempt = 0; ; ++attempt) {
                            if (transport->cancelled()) throw std::runtime_error("Request cancelled.");
                            std::this_thread::sleep_for(std::chrono::milliseconds(300));
                            try { inventory = transport->request(selectedPort, L"/api/tags"); break; }
                            catch (const std::exception&) { if (attempt == 19 || transport->cancelled()) throw; }
                        }
                    }
                    if (newJob == Job::Pull) {
                        pull_model(*transport, selectedPort, selectedModel);
                        inventory = transport->request(selectedPort, L"/api/tags");
                    }
                    auto list = parse_models(inventory);
                    if (newJob == Job::Pull && std::find(list.begin(), list.end(), selectedModel) == list.end())
                        throw std::runtime_error("Downloaded model is missing from the Ollama inventory. Check the connection.");
                    std::lock_guard lock(mutex); pendingModels = std::move(list);
                } else {
                    auto parsed = parse_response(transport->request(selectedPort, L"/api/chat",
                        make_request(text, selectedModel, settings).dump()));
                    if (transport->cancelled()) throw std::runtime_error("Request cancelled.");
                    std::lock_guard lock(mutex); pendingResult = std::move(parsed);
                }
            } catch (const std::exception& e) {
                std::lock_guard lock(mutex); pendingError = e.what();
            }
            done = true;
        });
    }
    void poll() {
        if (!done.exchange(false)) return;
        if (worker.joinable()) worker.join();
        std::lock_guard lock(mutex);
        error = pendingError;
        if (job == Job::Check || job == Job::Pull) {
            connected = error.empty();
            models = std::move(pendingModels);
            modelSettingsOpen = !connected || models.empty();
            if (job == Job::Pull) setupStatus = error.empty() ? "READY: " + model : "Model download did not complete.";
            if (job == Job::Check && connected && !models.empty() && std::find(models.begin(), models.end(), model) == models.end())
                model = models.front();
        } else if (error.empty()) {
            result = std::move(pendingResult); output = result.text; stale = false;
        }
        running = false; job = Job::None;
    }
    void setup(const std::string& chosenModel) {
        if (running) return;
        model = chosenModel;
        setupStatus = "Downloading " + model + " through local Ollama...";
        modelSettingsOpen = true;
        begin(Job::Pull);
    }
};
static ImVec4 color(float r, float g, float b) { return {r/255, g/255, b/255, 1}; }
static void theme() {
    auto& s = ImGui::GetStyle();
    s.WindowPadding = {24, 24}; s.FramePadding = {12, 9}; s.ItemSpacing = {12, 12};
    s.WindowRounding = 0; s.ChildRounding = 12; s.FrameRounding = 8; s.PopupRounding = 8;
    s.GrabRounding = 8; s.ScrollbarRounding = 8; s.ChildBorderSize = 1; s.FrameBorderSize = 0;
    s.CellPadding = {6, 0};
    auto* c = s.Colors;
    c[ImGuiCol_Text] = color(211, 218, 227);
    c[ImGuiCol_TextDisabled] = color(143, 154, 171);
    c[ImGuiCol_WindowBg] = color(19, 23, 30);
    c[ImGuiCol_ChildBg] = color(26, 32, 42);
    c[ImGuiCol_PopupBg] = color(29, 36, 47);
    c[ImGuiCol_Border] = color(47, 57, 73);
    c[ImGuiCol_FrameBg] = color(21, 27, 36);
    c[ImGuiCol_FrameBgHovered] = color(35, 45, 59);
    c[ImGuiCol_FrameBgActive] = color(42, 54, 68);
    c[ImGuiCol_Button] = color(36, 45, 58);
    c[ImGuiCol_ButtonHovered] = color(46, 60, 76);
    c[ImGuiCol_ButtonActive] = color(54, 70, 88);
    c[ImGuiCol_Header] = color(29, 37, 49);
    c[ImGuiCol_HeaderHovered] = color(39, 50, 65);
    c[ImGuiCol_HeaderActive] = color(47, 61, 77);
    c[ImGuiCol_CheckMark] = color(120, 194, 179);
    c[ImGuiCol_ScrollbarBg] = color(19, 23, 30);
    c[ImGuiCol_ScrollbarGrab] = color(53, 65, 82);
    c[ImGuiCol_ScrollbarGrabHovered] = color(67, 83, 104);
    c[ImGuiCol_ScrollbarGrabActive] = color(81, 99, 122);
    c[ImGuiCol_Separator] = color(47, 57, 73);
    c[ImGuiCol_TextSelectedBg] = {0.26f, 0.56f, 0.53f, 0.5f};
    c[ImGuiCol_NavHighlight] = color(120, 194, 179);
    s.ScaleAllSizes(scale);
}
static void muted(const char* text) { ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)); ImGui::TextWrapped("%s", text); ImGui::PopStyleColor(); }
static bool accent_button(const char* text, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, color(52,119,109));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, color(64,140,127));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, color(43,101,94));
    ImGui::PushStyleColor(ImGuiCol_Text, color(224,239,234));
    const bool clicked = ImGui::Button(text, size); ImGui::PopStyleColor(4); return clicked;
}
static void edit_changed(AppState& state) { if (!state.output.empty()) state.stale = true; }
static std::string style_label(const std::string& id) {
    if (id == "friendly") return "Дружелюбный";
    if (id == "brief") return "Краткий";
    if (id == "formal") return "Деловой";
    return "Нейтральный";
}
static bool disclosure(const char* id, const char* label, bool& open, const Layout& grid) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_Header));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
    if (ImGui::Button(id, {grid.width, grid.controlHeight})) open = !open;
    ImGui::PopStyleColor(3);
    const auto origin = ImGui::GetItemRectMin();
    const ImVec2 center{origin.x + 18 * scale, origin.y + grid.controlHeight / 2};
    auto* draw = ImGui::GetWindowDrawList();
    const auto tint = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if (open) draw->AddTriangleFilled({center.x-5*scale, center.y-3*scale}, {center.x+5*scale, center.y-3*scale}, {center.x, center.y+4*scale}, tint);
    else draw->AddTriangleFilled({center.x-3*scale, center.y-5*scale}, {center.x-3*scale, center.y+5*scale}, {center.x+4*scale, center.y}, tint);
    draw->AddText({origin.x + 36 * scale, origin.y + (grid.controlHeight - ImGui::GetTextLineHeight()) / 2}, ImGui::GetColorU32(ImGuiCol_Text), label);
    return open;
}
static void draw_ui(AppState& state) {
    state.poll();
    auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->Pos); ImGui::SetNextWindowSize(viewport->Size);
    ImGui::Begin("HINAM", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    const auto grid = Layout::make(ImGui::GetContentRegionAvail().x, viewport->Size.y, scale);
    const bool modelReady = state.connected && std::find(state.models.begin(), state.models.end(), state.model) != state.models.end();

    const float headerY = ImGui::GetCursorPosY();
    ImGui::BeginGroup();
    ImGui::PushFont(titleFont); ImGui::TextUnformatted("HINAM"); ImGui::PopFont();
    ImGui::PushFont(smallFont); muted("Honestly, I'am Not Me"); ImGui::PopFont();
    ImGui::EndGroup();
    const ImVec2 afterHeader = ImGui::GetCursorPos();
    const char* status = state.preview ? "PREVIEW / NO INFERENCE" : state.connected ? "Локальная LLM" : "Нет подключения";
    const float statusWidth = ImGui::CalcTextSize(status).x;
    ImGui::SetCursorPos({ImGui::GetWindowContentRegionMax().x - statusWidth, headerY + 8 * scale});
    ImGui::PushStyleColor(ImGuiCol_Text, state.connected ? color(120,194,179) : color(197,161,112));
    ImGui::TextUnformatted(status); ImGui::PopStyleColor();
    ImGui::SetCursorPos(afterHeader);
    muted("Смысл остаётся. Почерк меняется.");

    ImGui::BeginDisabled(state.running || state.preview);
    ImGui::TextUnformatted("Стиль редакции");
    const Tone tones[]{Tone::Auto, Tone::Neutral, Tone::Friendly, Tone::Brief, Tone::Formal};
    for (int i = 0; i < 5; ++i) {
        if (i) ImGui::SameLine(0, grid.gap);
        const bool selected = state.options.tone == tones[i];
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, color(43,77,75));
            ImGui::PushStyleColor(ImGuiCol_Text, color(157,215,201));
        }
        if (ImGui::Button(tone_label(tones[i]).c_str(), {grid.cell(5), grid.controlHeight})) {
            state.options.tone = tones[i]; edit_changed(state);
        }
        if (selected) ImGui::PopStyleColor(2);
    }
    ImGui::EndDisabled();

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {grid.padding, grid.padding});
    for (int panel = 0; panel < 2; ++panel) {
        if (panel) ImGui::SameLine(0, grid.gap);
        ImGui::BeginChild(panel ? "result-card" : "source-card", {grid.cell(2), grid.panelHeight}, ImGuiChildFlags_Borders);
        const float available = ImGui::GetContentRegionAvail().x;
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(panel ? "Редакция" : "Твоё сообщение");
        const float actionWidth = 112 * scale;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - actionWidth);
        ImGui::BeginDisabled(state.preview || (panel ? state.output.empty() : state.running.load()));
        if (ImGui::Button(panel ? "Скопировать" : "Пример", {actionWidth, grid.controlHeight})) {
            if (panel) { ImGui::SetClipboardText(state.output.c_str()); state.copied = std::chrono::steady_clock::now(); }
            else { state.input = "привет, я завтра после ночной в лаборатории освобожусь в 8:15, тогда и посмотрю, ок?"; edit_changed(state); }
        }
        ImGui::EndDisabled();
        ImGui::PushFont(smallFont); const float footerHeight = ImGui::GetTextLineHeight(); ImGui::PopFont();
        const float editorHeight = ImGui::GetContentRegionAvail().y - footerHeight - grid.gap;
        const ImVec2 editorOrigin = ImGui::GetCursorScreenPos();
        ImGui::BeginDisabled(!panel && state.running);
        auto& text = panel ? state.output : state.input;
        if (ImGui::InputTextMultiline(panel ? "##output" : "##input", &text, {available, editorHeight},
            panel || state.preview ? ImGuiInputTextFlags_ReadOnly : ImGuiInputTextFlags_None) && !panel) edit_changed(state);
        ImGui::EndDisabled();
        if (text.empty()) {
            const char* hint = panel ? "Здесь появится новая версия. Модель выберет тон и объяснит изменения." : "Напиши сообщение для теста…";
            const auto padding = ImGui::GetStyle().FramePadding;
            ImGui::GetWindowDrawList()->AddText(bodyFont, bodyFont->FontSize,
                {editorOrigin.x + padding.x, editorOrigin.y + padding.y},
                ImGui::GetColorU32(ImGuiCol_TextDisabled), hint, nullptr, available - 2 * padding.x);
        }
        ImGui::PushFont(smallFont);
        if (!panel) ImGui::TextDisabled("%zu / 16000 байт UTF-8", state.input.size());
        else if (state.stale) muted("Предыдущая версия — обнови редакцию.");
        else if (std::chrono::steady_clock::now() - state.copied < std::chrono::seconds(2)) muted("Скопировано в буфер обмена.");
        else muted(state.output.empty() ? "Результат появится после запроса." : style_label(state.result.style).c_str());
        ImGui::PopFont(); ImGui::EndChild();
    }
    ImGui::PopStyleVar();

    ImGui::BeginDisabled(state.running || state.preview);
    ImGui::BeginGroup();
    ImGui::AlignTextToFramePadding();
    if (ImGui::Checkbox("Обобщать личные детали", &state.options.generalize)) edit_changed(state);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Убирает ненужные зацепки. Проверь сохранность нужных фактов, сроков и сумм.");
    ImGui::EndGroup();
    ImGui::SameLine(ImGui::GetStyle().WindowPadding.x + grid.cell(2) + grid.gap);
    ImGui::SetNextItemWidth(grid.cell(2));
    if (ImGui::BeginCombo("##destination", state.options.destination.c_str())) {
        for (const char* value : {"Личная переписка", "Рабочая переписка", "Публичный пост"}) {
            if (ImGui::Selectable(value, state.options.destination == value)) { state.options.destination = value; edit_changed(state); }
        }
        ImGui::EndCombo();
    }
    ImGui::EndDisabled();

    ImGui::BeginDisabled(state.running || !modelReady || !has_text(state.input) || state.input.size() > 16000 || state.preview);
    if (accent_button("Подобрать стиль и изменить", {grid.cell(2), 44 * scale})) state.begin(Job::Rewrite);
    ImGui::EndDisabled();
    ImGui::SameLine(0, grid.gap);
    if (state.running) {
        if (ImGui::Button("Отменить", {112 * scale, 44 * scale})) state.http->cancel();
        ImGui::SameLine(0, grid.gap);
        const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - state.started).count();
        ImGui::TextDisabled("%s · %lld с", state.job == Job::Check ? "Проверка" : state.job == Job::Pull ? "Загрузка" : "Редакция", static_cast<long long>(seconds));
    } else {
        ImGui::AlignTextToFramePadding();
        muted(state.preview ? "Предпросмотр интерфейса" : !modelReady ? "Подключи модель в настройках ниже." : "Обработка на твоём компьютере");
    }
    if (!state.error.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, color(220,142,128)); ImGui::TextWrapped("%s", state.error.c_str()); ImGui::PopStyleColor();
    }
    if (!state.output.empty() && disclosure("##details-disclosure", "Почему этот стиль и что изменилось", state.detailsOpen, grid)) {
        ImGui::TextWrapped("%s", state.result.reason.c_str());
        for (const auto& edit : state.result.edits) ImGui::BulletText("%s", edit.c_str());
    }
    if (disclosure("##model-disclosure", "Локальная модель", state.modelSettingsOpen, grid)) {
        ImGui::BeginDisabled(state.running || state.preview);
        ImGui::SetNextItemWidth(grid.cell(2));
        if (ImGui::BeginCombo("##model", state.model.c_str())) {
            if (state.models.empty()) ImGui::TextDisabled("Установленных моделей пока нет.");
            for (const auto& name : state.models) if (ImGui::Selectable(name.c_str(), state.model == name)) { state.model = name; edit_changed(state); }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0, grid.gap);
        if (ImGui::Button("Проверить подключение", {grid.cell(2), grid.controlHeight})) state.begin(Job::Check);
        ImGui::EndDisabled();
        ImGui::BeginDisabled(state.running || state.port != 11434 || state.preview);
        if (ImGui::Button("Скачать DeepSeek 8B", {grid.cell(2), grid.controlHeight})) state.setup("deepseek-r1:8b");
        ImGui::SameLine(0, grid.gap);
        if (ImGui::Button("Скачать Qwen 1.7B", {grid.cell(2), grid.controlHeight})) state.setup("qwen3:1.7b");
        ImGui::EndDisabled();
        ImGui::PushFont(smallFont);
        muted("Ollama должна быть установлена. Веса: DeepSeek ≈ 5 ГБ, Qwen ≈ 1.4 ГБ.");
        if (!state.setupStatus.empty()) ImGui::TextWrapped("%s", state.setupStatus.c_str());
        ImGui::PopFont();
    }
    ImGui::PushFont(smallFont);
    muted("Сообщения не сохраняются приложением. Редакция снижает узнаваемость текста, но не гарантирует анонимность.");
    ImGui::PopFont(); ImGui::End();
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    auto argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    fs::path previewPath;
    int requestedWidth = 1024, requestedHeight = 820;
    bool previewEmpty = false;
    unsigned short requestedPort = 11434;
    for (int i = 1; i < argc; ++i) {
        const std::wstring arg(argv[i]);
        if (arg == L"--preview" && i + 1 < argc) previewPath = argv[++i];
        else if (arg == L"--preview-empty") previewEmpty = true;
        else if (arg == L"--width" && i + 1 < argc) requestedWidth = std::clamp(_wtoi(argv[++i]), 780, 1920);
        else if (arg == L"--height" && i + 1 < argc) requestedHeight = std::clamp(_wtoi(argv[++i]), 640, 1440);
        else if (arg == L"--port" && i + 1 < argc) {
            const int value = _wtoi(argv[++i]);
            if (value > 0 && value <= 65535) requestedPort = static_cast<unsigned short>(value);
        }
    }
    LocalFree(argv);
    ImGui_ImplWin32_EnableDpiAwareness();
    scale = previewPath.empty() ? ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0,0}, MONITOR_DEFAULTTOPRIMARY)) : 1.0f;
    WNDCLASSEXW wc{sizeof(wc), CS_CLASSDC, window_proc, 0, 0, instance, nullptr,
        LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"HINAMWindow", nullptr};
    RegisterClassExW(&wc);
    RECT windowRect{0, 0, static_cast<LONG>(requestedWidth * scale), static_cast<LONG>(requestedHeight * scale)};
    AdjustWindowRect(&windowRect, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"HINAM — Honestly, I'am Not Me", WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, windowRect.right - windowRect.left, windowRect.bottom - windowRect.top,
        nullptr, nullptr, instance, nullptr);
    if (!hwnd || !create_d3d(hwnd)) {
        if (previewPath.empty()) MessageBoxW(nullptr, L"Could not create a DirectX 11 window.", L"HINAM", MB_ICONERROR);
        cleanup_d3d(); if (hwnd) DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, instance); return 1;
    }
    BOOL darkTitlebar = TRUE;
    DwmSetWindowAttribute(hwnd, 20, &darkTitlebar, sizeof(darkTitlebar));
    IMGUI_CHECKVERSION(); ImGui::CreateContext();
    auto& io = ImGui::GetIO(); io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; io.LogFilename = nullptr;
    theme();
    ImFontGlyphRangesBuilder rangeBuilder;
    rangeBuilder.AddRanges(io.Fonts->GetGlyphRangesCyrillic());
    const ImWchar punctuationRanges[]{0x2000, 0x206f, 0x2190, 0x21ff, 0x2200, 0x22ff, 0};
    rangeBuilder.AddRanges(punctuationRanges);
    ImVector<ImWchar> glyphRanges; rangeBuilder.BuildRanges(&glyphRanges);
    const char* fontPath = "C:/Windows/Fonts/segoeui.ttf";
    bodyFont = io.Fonts->AddFontFromFileTTF(fontPath, 18 * scale, nullptr, glyphRanges.Data);
    titleFont = io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/segoeuib.ttf", 29 * scale, nullptr, glyphRanges.Data);
    smallFont = io.Fonts->AddFontFromFileTTF(fontPath, 14 * scale, nullptr, glyphRanges.Data);
    if (!bodyFont) bodyFont = io.Fonts->AddFontDefault();
    if (!titleFont) titleFont = bodyFont;
    if (!smallFont) smallFont = bodyFont;
    io.FontDefault = bodyFont;
    ImGui_ImplWin32_Init(hwnd); ImGui_ImplDX11_Init(device, context);
    AppState state; state.root = executable_dir(); state.port = requestedPort;
    state.preview = !previewPath.empty();
    if (state.preview) {
        // Fixed sample text for the UI preview.
        if (!previewEmpty) {
            state.connected = true; state.models = {state.model}; state.modelSettingsOpen = false;
            state.input = "привет,\nя завтра после ночной в лаборатории\nосвобожусь в 8:15, тогда и посмотрю, ок?";
            state.result = {"Привет! Посмотрю завтра утром, когда освобожусь. Подойдёт?", "friendly",
                "Дружелюбный тон подходит для личной переписки.", {"Обобщены ненужные сведения о распорядке.", "Упрощена пунктуация."}};
            state.output = state.result.text;
        }
    } else {
        state.begin(Job::Check);
        ShowWindow(hwnd, SW_SHOWDEFAULT); UpdateWindow(hwnd);
    }
    const HRESULT comStatus = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int frames = 0, exitCode = 0;
    bool quit = false;
    while (!quit) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg); DispatchMessageW(&msg); if (msg.message == WM_QUIT) quit = true;
        }
        if (quit) break;
        if (IsIconic(hwnd)) { std::this_thread::sleep_for(std::chrono::milliseconds(30)); continue; }
        if (resizeWidth && resizeHeight) {
            destroy_target();
            const auto hr = swapchain->ResizeBuffers(0, resizeWidth, resizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            resizeWidth = resizeHeight = 0;
            if (FAILED(hr) || !create_target()) break;
        }
        ImGui_ImplDX11_NewFrame(); ImGui_ImplWin32_NewFrame(); ImGui::NewFrame();
        draw_ui(state); ImGui::Render();
        const float clear[]{19.0f/255, 23.0f/255, 30.0f/255, 1};
        context->OMSetRenderTargets(1, &target, nullptr); context->ClearRenderTargetView(target, clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (state.preview && ++frames >= 3) {
            exitCode = save_render_png(device, context, swapchain, previewPath) ? 0 : 2;
            break;
        }
        const auto hr = swapchain->Present(1, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) break;
    }
    if (state.http) state.http->cancel();
    if (state.worker.joinable()) state.worker.join();
    ImGui_ImplDX11_Shutdown(); ImGui_ImplWin32_Shutdown(); ImGui::DestroyContext();
    cleanup_d3d(); DestroyWindow(hwnd); UnregisterClassW(wc.lpszClassName, instance);
    if (SUCCEEDED(comStatus)) CoUninitialize();
    return exitCode;
}
