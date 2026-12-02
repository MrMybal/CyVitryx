// CyVitryx - tests/AnimationAndFocusRegression.cpp
// Jalon 3 validation: CubicBezier curves, UiTimeline (+Slang shader uniforms + IUiSoundSink),
// CriticallyDampedSpring convergence, StateTransition, SpatialFocus on irregular grid,
// IPromptProvider, WorldSpaceUi 3D tilted cockpit raycast (LWC), and UiContext end-to-end.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cyskalyr/core/Constants.h>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/linear/Quat.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] AnimationAndFocusRegression.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

#define CHECK(expr) check((expr), #expr, __LINE__)

struct MockSoundSink final : cyvitryx::IUiSoundSink {
    std::vector<cyvitryx::UiSoundEvent> events;
    void playUiSound(const cyvitryx::UiSoundEvent& ev) override { events.push_back(ev); }
};

void testBezierAndTimelineWithShaderUniforms() {
    using namespace cyvitryx;
    CHECK(approx(CubicBezierCurve::linear().evaluate(0.35f), 0.35f, 1e-5f));
    CHECK(approx(CubicBezierCurve::easeInOut().evaluate(0.5f), 0.5f, 1e-4f));
    CHECK(CubicBezierCurve::easeOutBack().evaluate(0.65f) > 1.0f); // overshoot by design

    WidgetTree tree;
    UiMaterialLibrary materials;
    const WidgetId panel = widgets::createPanel(tree, tree.root(), "HoloPanel");
    tree.get(panel)->material = materials.instantiate(materials.hologramId());
    tree.get(panel)->hasCustomMaterial = true;

    MockSoundSink soundSink;
    UiTimelinePlayer player;
    player.setSoundSink(&soundSink);

    UiTimeline tl;
    tl.name = "HoloIntro";
    tl.durationSec = 1.0f;

    TimelineTrack txTrack{panel, TimelineProperty::TranslateX, {}, {}};
    txTrack.keyframes.push_back(TimelineKeyframe::scalar(0.0f, -200.0f, CubicBezierCurve::easeOutCubic()));
    txTrack.keyframes.push_back(TimelineKeyframe::scalar(1.0f, 0.0f, CubicBezierCurve::linear()));
    tl.tracks.push_back(txTrack);

    TimelineTrack shaderSpeedTrack{panel, TimelineProperty::MaterialScalar, Name("scanlineSpeed"), {}};
    shaderSpeedTrack.keyframes.push_back(TimelineKeyframe::scalar(0.0f, 1.0f, CubicBezierCurve::linear()));
    shaderSpeedTrack.keyframes.push_back(TimelineKeyframe::scalar(1.0f, 9.0f, CubicBezierCurve::linear()));
    tl.tracks.push_back(shaderSpeedTrack);

    TimelineTrack shaderColorTrack{panel, TimelineProperty::MaterialColor, Name("holoColor"), {}};
    shaderColorTrack.keyframes.push_back(TimelineKeyframe::color(0.0f, Color{0.0f, 0.5f, 1.0f, 1.0f}, CubicBezierCurve::linear()));
    shaderColorTrack.keyframes.push_back(TimelineKeyframe::color(1.0f, Color{1.0f, 0.5f, 0.0f, 1.0f}, CubicBezierCurve::linear()));
    tl.tracks.push_back(shaderColorTrack);

    tl.events.push_back({0.5f, Name("Halfway"), Name("sfx.holo_chime"), panel, 0.8f, 1.1f});

    const TimelineId tlId = player.addTimeline(std::move(tl));
    player.play(tlId, true);

    // Step 0.25s -> before event
    player.tick(0.25f, tree);
    CHECK(soundSink.events.empty());
    CHECK(approx(tree.get(panel)->material.getScalar(Name("scanlineSpeed")), 3.0f, 1e-3f));
    CHECK(tree.get(panel)->transform.translation.x > -100.0f); // easeOutCubic moves quickly at start

    // Step another 0.30s (t = 0.55s) -> crosses 0.5s sound event!
    player.tick(0.30f, tree);
    CHECK(soundSink.events.size() == 1);
    CHECK(soundSink.events[0].soundCue == Name("sfx.holo_chime"));
    CHECK(approx(tree.get(panel)->material.getScalar(Name("scanlineSpeed")), 5.4f, 1e-2f));
    CHECK(approx(tree.get(panel)->material.getColor(Name("holoColor")).r, 0.55f, 1e-2f));

    // Step past end -> clamped & stopped
    player.tick(0.60f, tree);
    CHECK(player.activeTimelineCount() == 0);
    CHECK(approx(tree.get(panel)->transform.translation.x, 0.0f, 1e-4f));
    CHECK(approx(tree.get(panel)->material.getScalar(Name("scanlineSpeed")), 9.0f, 1e-4f));
}

void testSpringsAndStateTransitions() {
    using namespace cyvitryx;
    WidgetTree tree;
    UiMaterialLibrary materials;
    const WidgetId btn = widgets::createButton(tree, tree.root(), "Launch", "LaunchBtn");
    tree.get(btn)->material = materials.instantiate(materials.hologramId());
    tree.get(btn)->hasCustomMaterial = true;

    // 1. CriticallyDampedSpring convergence (monotonic, no overshoot)
    SpringAnimator springs;
    springs.setTarget(btn, SpringProperty::ScaleX, 1.0f, 1.25f, 20.0f);
    f32 prevScale = 1.0f;
    for (int i = 0; i < 60; ++i) {
        springs.tick(1.0f / 60.0f, tree);
        const f32 s = tree.get(btn)->transform.scale.x;
        CHECK(s >= prevScale - 1e-5f);
        CHECK(s <= 1.25f + 1e-4f);
        prevScale = s;
    }
    CHECK(approx(tree.get(btn)->transform.scale.x, 1.25f, 1e-3f));
    CHECK(springs.activeCount() == 0);

    // 2. StateTransitionController animating both scale and Slang material uniform
    StateTransitionController states;
    StateTransitionConfig cfg{};
    cfg.widget = btn;
    cfg.durationSec = 0.2f;
    cfg.curve = CubicBezierCurve::linear();
    cfg.poses[static_cast<usize>(UiVisualState::Normal)] = {
        true, {0, 0}, {1.0f, 1.0f}, 1.0f, false, {}, true, Name("fresnelGlow"), 0.5f};
    cfg.poses[static_cast<usize>(UiVisualState::Hovered)] = {
        true, {0, -4.0f}, {1.1f, 1.1f}, 1.0f, false, {}, true, Name("fresnelGlow"), 1.5f};
    cfg.poses[static_cast<usize>(UiVisualState::Pressed)] = {
        true, {0, 2.0f}, {0.95f, 0.95f}, 0.9f, false, {}, true, Name("fresnelGlow"), 2.0f};
    states.registerWidget(cfg);

    states.tick(0.016f, tree); // initializes to Normal
    CHECK(approx(tree.get(btn)->material.getScalar(Name("fresnelGlow")), 0.5f));

    // Switch to Hovered and advance halfway (0.1s of 0.2s)
    tree.get(btn)->state |= UiStateFlags::Hovered;
    states.tick(0.1f, tree);
    CHECK(approx(tree.get(btn)->material.getScalar(Name("fresnelGlow")), 1.0f, 1e-2f));
    CHECK(approx(tree.get(btn)->transform.scale.x, 1.05f, 1e-2f));

    // Complete hover transition
    states.tick(0.15f, tree);
    CHECK(approx(tree.get(btn)->material.getScalar(Name("fresnelGlow")), 1.5f, 1e-3f));
}

void testIrregularGridSpatialFocusAndPrompts() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({1280.0f, 720.0f, 1.0f, {}});

    // Irregular layout:
    //   [TopWide  (100, 100, 320x60)]
    //   [MidLeft  (100, 220, 140x60)]   [MidRight (280, 210, 140x80)]
    //   [BotCenter (180, 340, 160x60)]
    auto makeBtn = [&](const char* name, f32 x, f32 y, f32 w, f32 h) {
        WidgetId id = widgets::createButton(ctx.tree(), ctx.tree().root(), name, name);
        WidgetNode* n = ctx.tree().get(id);
        n->layout.anchor = AnchorProps::topLeft(x, y);
        n->layout.width = Length::px(w);
        n->layout.height = Length::px(h);
        return id;
    };

    const WidgetId topWide = makeBtn("TopWide", 100.0f, 100.0f, 320.0f, 60.0f);
    const WidgetId midLeft = makeBtn("MidLeft", 100.0f, 220.0f, 140.0f, 60.0f);
    const WidgetId midRight = makeBtn("MidRight", 280.0f, 210.0f, 140.0f, 80.0f);
    const WidgetId botCenter = makeBtn("BotCenter", 180.0f, 340.0f, 160.0f, 60.0f);
    ctx.update(1.0f / 60.0f);

    CHECK(ctx.focus().setFocus(ctx.tree(), midLeft));
    CHECK(ctx.focus().focusedWidget() == midLeft);

    // Right -> MidRight
    ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::DpadRight, UiInputDevice::GamepadXbox));
    CHECK(ctx.focus().focusedWidget() == midRight);

    // Up -> TopWide
    ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::DpadUp, UiInputDevice::GamepadXbox));
    CHECK(ctx.focus().focusedWidget() == topWide);

    // Down -> MidLeft or MidRight, then Left -> MidLeft
    ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::DpadDown, UiInputDevice::GamepadXbox));
    CHECK(ctx.focus().focusedWidget() == midLeft || ctx.focus().focusedWidget() == midRight);
    ctx.focus().setFocus(ctx.tree(), midRight);
    ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::DpadLeft, UiInputDevice::GamepadPlayStation));
    CHECK(ctx.focus().focusedWidget() == midLeft);

    // Down -> BotCenter
    ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::DpadDown, UiInputDevice::GamepadPlayStation));
    CHECK(ctx.focus().focusedWidget() == botCenter);

    // Focus ring spring smoothly approaches botCenter
    for (int i = 0; i < 45; ++i) {
        ctx.update(1.0f / 60.0f);
    }
    CHECK(approx(ctx.focus().focusRingRect().x, 180.0f, 2.0f));
    CHECK(approx(ctx.focus().focusRingRect().y, 340.0f, 2.0f));

    // Device-aware prompt resolution (switched to PlayStation on last input)
    UiPromptGlyph prompt{};
    CHECK(ctx.resolvePrompt(Name("ui.accept"), prompt));
    CHECK(prompt.label == "(Cross)");
}

void testWorldSpaceTiltedCockpitRaycast() {
    using namespace cyvitryx;
    using namespace cyskalyr;

    // Place a tilted 100cm x 50cm cockpit screen 100 km away (testing LWC f64 precision!)
    // Tilted +45 deg yaw about +Z and -30 deg pitch about +Y
    const DVec3 cockpitOrigin{1.0e7, -2.5e6, 5000.0}; // 100 km in cm!
    const Quat yaw = Quat::fromAxisAngle(Vec3::up(), Constants<f32>::quarterPi);
    const Quat pitch = Quat::fromAxisAngle(Vec3::right(), -Constants<f32>::pi / 6.0f);
    const Quat orientation = normalize(yaw * pitch);

    WorldSpacePanelDesc desc{};
    desc.worldPose = WorldRigidTransform{cockpitOrigin, orientation};
    desc.widthCm = 100.0f;
    desc.heightCm = 50.0f;
    desc.pixelWidth = 1000.0f;
    desc.pixelHeight = 500.0f;
    desc.twoSided = false;

    WorldSpacePanel panel(desc);

    // Cast a ray from 120 cm in front of the panel directly at UV (0.75, 0.25)
    const DVec3 targetPoint = panel.uvToWorldPoint({0.75f, 0.25f});
    const Vec3 frontNormal = transformDirection(desc.worldPose, Vec3::forward());
    const DVec3 rayStart = targetPoint + DVec3(frontNormal) * 120.0;
    const DRay worldRay = DRay::fromTo(rayStart, targetPoint);

    WorldUiRayHit hit{};
    CHECK(panel.raycastWorld(worldRay, hit));
    CHECK(hit.hit);
    CHECK(hit.frontFace);
    CHECK(approx(hit.distance, 120.0f, 1e-2f));
    CHECK(approx(hit.uv.x, 0.75f, 1e-3f));
    CHECK(approx(hit.uv.y, 0.25f, 1e-3f));
    CHECK(approx(hit.pixelPos.x, 750.0f, 0.5f));
    CHECK(approx(hit.pixelPos.y, 125.0f, 0.5f));

    // Ray from behind the panel must be rejected when twoSided == false
    const DVec3 backStart = targetPoint - DVec3(frontNormal) * 120.0;
    const DRay backRay = DRay::fromTo(backStart, targetPoint);
    WorldUiRayHit backHit{};
    CHECK(!panel.raycastWorld(backRay, backHit));

    // Ray outside bounds (UV 1.2, 0.5) must miss
    const DVec3 outsidePt = panel.uvToWorldPoint({1.2f, 0.5f});
    const DRay missRay = DRay::fromTo(outsidePt + DVec3(frontNormal) * 80.0, outsidePt);
    WorldUiRayHit missHit{};
    CHECK(!panel.raycastWorld(missRay, missHit));

    // Forward valid cockpit ray hit into a live UiContext button click!
    UiContext cockpitUi;
    cockpitUi.setDisplayMetrics({1000.0f, 500.0f, 1.0f, {}});
    const WidgetId fireBtn = widgets::createButton(cockpitUi.tree(), cockpitUi.tree().root(), "FIRE", "FireBtn");
    cockpitUi.tree().get(fireBtn)->layout.anchor = AnchorProps::topLeft(700.0f, 100.0f);
    cockpitUi.tree().get(fireBtn)->layout.width = Length::px(120.0f);
    cockpitUi.tree().get(fireBtn)->layout.height = Length::px(60.0f);
    cockpitUi.update(1.0f / 60.0f);

    bool clicked = false;
    cockpitUi.setCallbacks({.onClick = [&](WidgetId id) { clicked = (id == fireBtn); }});
    CHECK(cockpitUi.pushInput(WorldSpacePanel::makePointerEvent(hit, UiInputEventKind::PointerDown)));
    CHECK(cockpitUi.pushInput(WorldSpacePanel::makePointerEvent(hit, UiInputEventKind::PointerUp)));
    CHECK(clicked);
}

} // namespace

int main() {
    testBezierAndTimelineWithShaderUniforms();
    testSpringsAndStateTransitions();
    testIrregularGridSpatialFocusAndPrompts();
    testWorldSpaceTiltedCockpitRaycast();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx AnimationAndFocusRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx AnimationAndFocusRegression PASSED (all Jalon 3 checks OK)\n");
    return EXIT_SUCCESS;
}
