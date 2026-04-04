# Dear ImGui — заметки

## Что это

Immediate Mode GUI библиотека для C++. Каждый кадр UI рисуется заново —
нет постоянных объектов виджетов. Оригинально создавалась для инструментов
внутри игровых движков.

Репозиторий: https://github.com/ocornut/imgui

---

## Как подключить (без внешних DLL)

Нужно: DirectX 11 (есть на любой Windows 10/11), imgui исходники.

```cmake
# CMakeLists.txt
add_executable(PitWall-ETS2
    src/main.cpp
    thirdparty/imgui/imgui.cpp
    thirdparty/imgui/imgui_draw.cpp
    thirdparty/imgui/imgui_tables.cpp
    thirdparty/imgui/imgui_widgets.cpp
    thirdparty/imgui/backends/imgui_impl_win32.cpp
    thirdparty/imgui/backends/imgui_impl_dx11.cpp
)

target_link_libraries(PitWall-ETS2
    d3d11.lib      # DirectX 11
    dxgi.lib
    d3dcompiler.lib
)
```

---

## Минимальный main loop

```cpp
// Инициализация
IMGUI_CHECKVERSION();
ImGui::CreateContext();
ImGuiIO& io = ImGui::GetIO();
io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

ImGui::StyleColorsDark();
ImGui_ImplWin32_Init(hwnd);
ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

// Главный цикл
while (running) {
    // Начало кадра
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    // --- UI код здесь ---
    RenderLauncher();   // или RenderDashboard()

    // Конец кадра
    ImGui::Render();
    g_pd3dDeviceContext->ClearRenderTargetView(...);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    g_pSwapChain->Present(1, 0);
}

// Очистка
ImGui_ImplDX11_Shutdown();
ImGui_ImplWin32_Shutdown();
ImGui::DestroyContext();
```

---

## Паттерны используемые в проекте

### Главное меню (Launcher)

```cpp
void RenderLauncher() {
    ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
    ImGui::SetNextWindowPos({0, 0});
    ImGui::Begin("PitWall ETS2", nullptr, ImGuiWindowFlags_NoDecoration);

    ImGui::Text("PitWall ETS2");
    ImGui::Separator();

    if (ImGui::Button("Установить плагин в ETS2", {300, 40}))
        InstallPlugin();

    if (ImGui::Button("Открыть панель", {300, 40}))
        SwitchToDashboard();

    ImGui::End();
}
```

### Прогресс-бар (например износ)

```cpp
ImGui::Text("Двигатель");
ImGui::SameLine();
float wear = telemetry.truck.wearEngine;  // 0.0 - 1.0
ImVec4 color = wear > 0.7f ? ImVec4(1,0,0,1) : ImVec4(0,1,0,1);
ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
ImGui::ProgressBar(1.0f - wear, {200, 0}, "");
ImGui::PopStyleColor();
```

### График реального времени

```cpp
static float speedHistory[128] = {};
static int   speedOffset = 0;

speedHistory[speedOffset] = telemetry.truck.speed * 3.6f; // в км/ч
speedOffset = (speedOffset + 1) % 128;

ImGui::PlotLines("Скорость", speedHistory, 128, speedOffset,
                 nullptr, 0.0f, 150.0f, {400, 80});
```

---

## Стилизация под инженерный вид

```cpp
void ApplyPitWallStyle() {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding    = 2.0f;
    style.FrameRounding     = 2.0f;
    style.ScrollbarRounding = 2.0f;
    style.GrabRounding      = 2.0f;
    style.TabRounding       = 2.0f;
    style.WindowBorderSize  = 1.0f;
    style.FramePadding      = {8, 4};
    style.ItemSpacing       = {6, 4};

    ImVec4* colors = style.Colors;
    colors[ImGuiCol_WindowBg]      = ImVec4(0.08f, 0.08f, 0.10f, 1.0f);
    colors[ImGuiCol_FrameBg]       = ImVec4(0.12f, 0.12f, 0.15f, 1.0f);
    colors[ImGuiCol_Header]        = ImVec4(0.15f, 0.30f, 0.50f, 1.0f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(0.20f, 0.40f, 0.65f, 1.0f);
    colors[ImGuiCol_Button]        = ImVec4(0.15f, 0.30f, 0.50f, 1.0f);
    colors[ImGuiCol_ButtonHovered] = ImVec4(0.20f, 0.40f, 0.65f, 1.0f);
    colors[ImGuiCol_CheckMark]     = ImVec4(0.30f, 0.70f, 1.00f, 1.0f);
    colors[ImGuiCol_PlotLines]     = ImVec4(0.30f, 0.70f, 1.00f, 1.0f);
    colors[ImGuiCol_Text]          = ImVec4(0.90f, 0.92f, 0.95f, 1.0f);
    colors[ImGuiCol_TextDisabled]  = ImVec4(0.40f, 0.42f, 0.45f, 1.0f);
}
```

---

## Шрифты

ImGui по умолчанию использует встроенный пиксельный шрифт.
Для профессионального вида рекомендуется подключить TTF:

```cpp
ImGuiIO& io = ImGui::GetIO();
io.Fonts->AddFontFromFileTTF("assets/fonts/JetBrainsMono-Regular.ttf", 14.0f);
```

Хорошие шрифты для инженерного UI:
- JetBrains Mono (моноширинный, технический вид)
- Inter (современный, чистый)
- IBM Plex Mono

Шрифты можно встроить в бинарник как массив байт через imgui_club/binary_to_compressed_c.
