#include "frontend.hpp"

#include <SDL3/SDL.h>
#include <backends/imgui_impl_sdl3.h>
#include <backends/imgui_impl_sdlrenderer3.h>
#include <imgui.h>

#include <charconv>
#include <cstdio>

namespace oly::inspector_imgui::detail {
  namespace {
    constexpr double RebuildSeconds = 0.5;
    constexpr uint32_t PageSize = 50;
    constexpr float PanelWidth = 420.0f;
    constexpr float PanelHeight = 300.0f;
    constexpr float EntityListHeight = 90.0f;
    constexpr ImVec4 ErrorColor{1.0f, 0.4f, 0.4f, 1.0f};

    bool filterEvent(void* userData, const SDL_Event& event) {
      return static_cast<Frontend*>(userData)->consume(event);
    }

    const char* describe(inspector::WriteError error) {
      switch (error) {
        case inspector::WriteError::None:
          return "";
        case inspector::WriteError::UnknownPath:
          return "unknown path";
        case inspector::WriteError::DeadEntity:
          return "the entity is dead";
        case inspector::WriteError::DoesNotFit:
          return "does not fit the field";
        case inspector::WriteError::UnknownEnumValue:
          return "not a value of the enum";
        case inspector::WriteError::EntityFieldIsReadOnly:
          return "an entity field is read-only";
      }

      return "";
    }

    std::string entityText(ecs::Entity entity) {
      return std::to_string(entity.index) + ":" + std::to_string(entity.generation);
    }

    bool parseEntity(const char* text, ecs::Entity& entity) {
      const char* end = text + std::char_traits<char>::length(text);
      const std::from_chars_result first = std::from_chars(text, end, entity.index);

      if (first.ec != std::errc{} || first.ptr == end || *first.ptr != ':') {
        return false;
      }

      const std::from_chars_result second = std::from_chars(first.ptr + 1, end, entity.generation);

      return second.ec == std::errc{} && second.ptr == end;
    }

    std::string joinNames(const std::vector<std::string_view>& names) {
      std::string joined;

      for (const std::string_view name : names) {
        joined += joined.empty() ? "" : " + ";
        joined += name;
      }

      return joined.empty() ? "(empty)" : joined;
    }

    std::string labelOf(const inspector::FieldRow& row) {
      if (row.kind == inspector::RowKind::Type) {
        return row.path;
      }

      return row.path.substr(row.path.rfind('.') + 1);
    }
  }

  Frontend::Frontend(app::Engine& engine, native_host::Surface& surface, inspector::Plugin& inspector)
    : engine_(engine),
      surface_(surface),
      inspector_(inspector),
      context_(ImGui::CreateContext()) {
    ImGui::SetCurrentContext(context_);
    ImGui::GetIO().IniFilename = nullptr;
    ImGui_ImplSDL3_InitForSDLRenderer(surface_.window(), surface_.renderer());
    ImGui_ImplSDLRenderer3_Init(surface_.renderer());
    filter_ = surface_.addEventFilter(&filterEvent, this);
  }

  Frontend::~Frontend() {
    surface_.removeEventFilter(filter_);
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(context_);
  }

  bool Frontend::insidePanel(float x, float y) const {
    return x >= panel_.left && x < panel_.right && y >= panel_.top && y < panel_.bottom;
  }

  bool Frontend::archetypeSelected() const {
    return selectedArchetype_ >= 0 && static_cast<size_t>(selectedArchetype_) < listing_.archetypes.size();
  }

  bool Frontend::consume(const SDL_Event& event) {
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDL3_ProcessEvent(&event);

    switch (event.type) {
      case SDL_EVENT_MOUSE_BUTTON_DOWN: {
        const bool taken = insidePanel(event.button.x, event.button.y) || popupOpen_;
        dragging_ = dragging_ || taken;

        return taken;
      }
      case SDL_EVENT_MOUSE_MOTION:
        return dragging_ || popupOpen_ || insidePanel(event.motion.x, event.motion.y);
      case SDL_EVENT_MOUSE_BUTTON_UP:
        dragging_ = false;

        return false;
      case SDL_EVENT_KEY_DOWN:
        return ImGui::GetIO().WantCaptureKeyboard;
      default:
        return false;
    }
  }

  void Frontend::draw(const app::StepInfo& step) {
    ImGui::SetCurrentContext(context_);
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
    drawPanel(step);
    ImGui::Render();

    SDL_Renderer* renderer = surface_.renderer();
    int width = 0;
    int height = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    SDL_GetRenderLogicalPresentation(renderer, &width, &height, &mode);

    SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
    SDL_SetRenderLogicalPresentation(renderer, width, height, mode);
  }

  void Frontend::rebuild() {
    listing_ = inspector_.list();
    resourceRows_ = inspector_.resourceRows();
    page_ = archetypeSelected() ? inspector_.page(static_cast<uint32_t>(selectedArchetype_), pageFirst_, PageSize) : std::vector<ecs::Entity>{};
    componentRows_ = inspector_.componentRows(selected_);
    stale_ = false;
  }

  void Frontend::select(ecs::Entity entity) {
    selected_ = entity;
    const std::string text = entityText(entity);
    std::snprintf(entityField_, sizeof(entityField_), "%s", text.c_str());
    stale_ = true;
  }

  void Frontend::drawPanel(const app::StepInfo& step) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Once);
    ImGui::SetNextWindowSize(ImVec2(PanelWidth, PanelHeight), ImGuiCond_Once);

    collapsed_ = !ImGui::Begin("Inspector");
    const ImVec2 position = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    panel_ = {position.x, position.y, position.x + size.x, position.y + size.y};

    if (!collapsed_) {
      if (stale_ || step.time - lastRebuild_ >= RebuildSeconds) {
        rebuild();
        lastRebuild_ = step.time;
      }

      drawControls();
      drawRows(resourceRows_, true);
      drawArchetypes();
      drawEntities();
      drawRows(componentRows_, false);
    }

    ImGui::End();
    popupOpen_ = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel);
  }

  void Frontend::drawControls() {
    bool paused = engine_.paused();

    if (ImGui::Checkbox("Pause", &paused)) {
      if (paused) {
        engine_.pause();
      } else {
        engine_.resume();
      }
    }

    ImGui::SameLine();

    if (ImGui::Button("Refresh")) {
      stale_ = true;
    }
  }

  void Frontend::drawArchetypes() {
    if (!ImGui::TreeNodeEx("Archetypes", ImGuiTreeNodeFlags_DefaultOpen)) {
      return;
    }

    for (size_t index = 0; index < listing_.archetypes.size(); ++index) {
      const inspector::ArchetypeSummary& archetype = listing_.archetypes[index];
      const std::string label = joinNames(archetype.components) + "  (" + std::to_string(archetype.rowCount) + ")";
      ImGui::PushID(static_cast<int>(index));

      if (ImGui::Selectable(label.c_str(), selectedArchetype_ == static_cast<int>(index))) {
        selectedArchetype_ = static_cast<int>(index);
        pageFirst_ = 0;
        stale_ = true;
      }

      ImGui::PopID();
    }

    ImGui::TreePop();
  }

  void Frontend::drawEntities() {
    if (archetypeSelected()) {
      const uint32_t rowCount = listing_.archetypes[static_cast<size_t>(selectedArchetype_)].rowCount;

      if (ImGui::Button("<") && pageFirst_ >= PageSize) {
        pageFirst_ -= PageSize;
        stale_ = true;
      }

      ImGui::SameLine();

      if (ImGui::Button(">") && pageFirst_ + PageSize < rowCount) {
        pageFirst_ += PageSize;
        stale_ = true;
      }

      ImGui::SameLine();
      ImGui::Text("rows %u..%u of %u", pageFirst_, pageFirst_ + static_cast<uint32_t>(page_.size()), rowCount);
    }

    ImGui::BeginChild("entities", ImVec2(0.0f, EntityListHeight), ImGuiChildFlags_Borders);

    for (const ecs::Entity entity : page_) {
      const std::string label = entityText(entity);

      if (ImGui::Selectable(label.c_str(), entity == selected_)) {
        select(entity);
      }
    }

    ImGui::EndChild();

    ecs::Entity typed = ecs::NullEntity;

    if (ImGui::InputText("entity", entityField_, sizeof(entityField_), ImGuiInputTextFlags_EnterReturnsTrue) && parseEntity(entityField_, typed)) {
      select(typed);
    }
  }

  void Frontend::drawRows(const std::vector<inspector::FieldRow>& rows, bool resource) {
    if (resource && !ImGui::TreeNodeEx("Resources", ImGuiTreeNodeFlags_DefaultOpen)) {
      return;
    }

    std::vector<uint32_t> open;
    uint32_t skipBelow = UINT32_MAX;

    for (const inspector::FieldRow& row : rows) {
      while (!open.empty() && open.back() >= row.depth) {
        ImGui::TreePop();
        open.pop_back();
      }

      if (skipBelow != UINT32_MAX && row.depth > skipBelow) {
        continue;
      }

      skipBelow = UINT32_MAX;
      const std::string label = labelOf(row);
      ImGui::PushID(row.path.c_str());

      if (row.kind != inspector::RowKind::Value) {
        const ImGuiTreeNodeFlags flags = row.kind == inspector::RowKind::Type ? ImGuiTreeNodeFlags_DefaultOpen : ImGuiTreeNodeFlags_None;

        if (ImGui::TreeNodeEx(label.c_str(), flags)) {
          open.push_back(row.depth);
        } else {
          skipBelow = row.depth;
        }
      } else if (const std::optional<std::string> text = valueWidget(row, label.c_str(), edit_)) {
        const inspector::WriteError error = resource ? inspector_.writeResource(row.path, *text) : inspector_.write(selected_, row.path, *text);
        failure_ = {row.path, error};
        stale_ = true;
      }

      if (failure_.error != inspector::WriteError::None && failure_.path == row.path) {
        ImGui::SameLine();
        ImGui::TextColored(ErrorColor, "%s", describe(failure_.error));
      }

      ImGui::PopID();
    }

    for (size_t index = 0; index < open.size(); ++index) {
      ImGui::TreePop();
    }

    if (resource) {
      ImGui::TreePop();
    }
  }
}
