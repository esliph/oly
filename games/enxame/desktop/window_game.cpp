#include "window_game.hpp"

#include <memory>
#include <string>
#include <utility>

#include "assets.hpp"
#include "frame_report.hpp"
#include "oly/app/system_parameters.hpp"
#include "oly/assets/file_source.hpp"
#include "oly/camera2d/plugin.hpp"
#include "oly/input/action_map.hpp"
#include "oly/input/physical_button.hpp"
#include "oly/render2d/plugin.hpp"
#include "railgun/schema.generated.hpp"
#include "schema.generated.hpp"
#include "terrain_chunks.hpp"
#include "window_sprites.hpp"

namespace enxame {

  namespace {

    constexpr int WindowWidth = 1280;
    constexpr int WindowHeight = 720;

    ScenarioId windowScenario = ScenarioId::Playable;
    uint32_t windowSize = 0;
    std::string windowAssetDirectory;
    std::string windowFrameReportPath;

    struct ViewFromCamera {};

    void copyLateCamera(oly::app::FrameRes<const oly::camera2d::LateCamera> late, oly::app::FrameRes<oly::render2d::View> view) {
      const oly::camera2d::Camera& camera = late->camera;

      *view = oly::render2d::View{camera.zoom, oly::render2d::ViewCenter{camera.x + late->offset.x, camera.y + late->offset.y}};
    }

    // Playable and S7 read their chunks from the folder already; the other scenarios provide no source.
    void provideAssetFolder(oly::app::Engine& engine) {
      if (windowScenario == ScenarioId::Playable || windowScenario == ScenarioId::S7) {
        return;
      }

      engine.provideService<oly::assets::AssetSource>("enxame", std::make_unique<oly::assets::FileSource>(windowAssetDirectory));
      engine.chooseService<oly::assets::AssetSource>("enxame");
    }

    void addWindowDraw(oly::app::Engine& engine) {
      provideAssetFolder(engine);

      const oly::assets::Handle<oly::render2d::Atlas> atlas = engine.assets().load<oly::render2d::Atlas>(AtlasPath);

      engine.world().insertResource(WindowAtlas{atlas});
      engine.addPhase<WindowSync>(oly::app::FixedStep{}).after<oly::camera2d::Framing>();
      addWindowSprites(engine);

      if (engine.world().tryResource<TileMap>() != nullptr) {
        createTerrainChunks(engine, atlas);
        engine.addSystem<&syncTerrainChunks>(WindowSync{}, "syncTerrainChunks");
      }

      engine.addPhase<ViewFromCamera>(oly::app::Frame{}).after<oly::camera2d::LateView>().before<oly::app::Render>();
      engine.addSystem<&copyLateCamera>(ViewFromCamera{}, "copyLateCamera");

      if (!windowFrameReportPath.empty()) {
        addFrameReport(engine, windowFrameReportPath);
      }
    }

  }

  void setWindowScenario(ScenarioId scenario, uint32_t size, std::string assetDirectory, std::string frameReportPath) {
    windowScenario = scenario;
    windowSize = size;
    windowAssetDirectory = std::move(assetDirectory);
    windowFrameReportPath = std::move(frameReportPath);
  }

  EnxameGame::EnxameGame()
    : Game({"enxame", WindowWidth, WindowHeight}, {.threadCount = 0, .pipelined = true}) {}

  void EnxameGame::onStart(oly::app::Engine& engine, oly::native_host::Window& window) {
    using oly::input::Key;

    oly::input::ActionMap& actionMap = engine.actions();

    actionMap.bind(oly::camera2d::pan, {Key::W, Key::S, Key::A, Key::D});
    actionMap.bind(oly::camera2d::zoomIn, Key::E);
    actionMap.bind(oly::camera2d::zoomOut, Key::Q);
    actionMap.bind(railgun::fire, Key::Space);

    window.setLogicalSize({LogicalWidth, LogicalHeight});
    configureScenario(windowScenario, windowSize, engine, windowAssetDirectory);
    createWorld(windowScenario, windowSize, engine);
    addWindowDraw(engine);
  }

}
