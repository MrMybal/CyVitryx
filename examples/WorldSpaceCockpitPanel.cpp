// CyVitryx Example — WorldSpaceCockpitPanel.cpp
// Demonstrates a diegetic 3D cockpit console at LWC coordinates with Ray3f -> local UV interaction.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cyskalyr/core/Constants.h>
#include <cyskalyr/linear/Quat.h>

#include <cstdio>

int main() {
    using namespace cyvitryx;
    using namespace cyskalyr;

    WorldSpacePanelDesc desc{};
    desc.worldPose = WorldRigidTransform{DVec3{500000.0, 120000.0, 350.0},
                                         Quat::fromAxisAngle(Vec3::right(), -Constants<f32>::pi / 8.0f)};
    desc.widthCm = 90.0f;
    desc.heightCm = 50.0f;
    desc.pixelWidth = 1280.0f;
    desc.pixelHeight = 720.0f;

    WorldSpacePanel panel(desc);

    UiContext terminal;
    terminal.setDisplayMetrics({desc.pixelWidth, desc.pixelHeight, 1.0f, {}});
    const WidgetId engageBtn = widgets::createButton(terminal.tree(), terminal.tree().root(), "ENGAGE HYPERDRIVE");
    terminal.tree().get(engageBtn)->layout.anchor = AnchorProps::center();
    terminal.tree().get(engageBtn)->layout.width = Length::px(300.0f);
    terminal.tree().get(engageBtn)->layout.height = Length::px(80.0f);
    terminal.update(1.0f / 60.0f);

    bool engaged = false;
    terminal.setCallbacks({.onClick = [&](WidgetId id) { engaged = (id == engageBtn); }});

    // Cast pilot gaze/laser ray directly at center of tilted cockpit console
    const DVec3 centerWorld = panel.uvToWorldPoint({0.5f, 0.5f});
    const Vec3 normal = transformDirection(desc.worldPose, Vec3::forward());
    const DRay pilotRay = DRay::fromTo(centerWorld + DVec3(normal) * 75.0, centerWorld);

    WorldUiRayHit hit{};
    if (panel.raycastWorld(pilotRay, hit)) {
        terminal.pushInput(WorldSpacePanel::makePointerEvent(hit, UiInputEventKind::PointerDown));
        terminal.pushInput(WorldSpacePanel::makePointerEvent(hit, UiInputEventKind::PointerUp));
    }

    std::printf("WorldSpaceCockpitPanel: hit=%s uv=(%.2f,%.2f) px=(%.1f,%.1f) hyperdrive=%s\n",
                hit.hit ? "YES" : "NO", hit.uv.x, hit.uv.y, hit.pixelPos.x, hit.pixelPos.y,
                engaged ? "ENGAGED" : "IDLE");
    return engaged ? 0 : 1;
}
