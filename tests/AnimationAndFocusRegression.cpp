// CyVitryx - tests/AnimationAndFocusRegression.cpp
// Jalon 3 validation: CubicBezier curves, UiTimeline (+Slang shader uniforms + IUiSoundSink),
// CriticallyDampedSpring convergence, StateTransition, SpatialFocus on irregular grid,
// IPromptProvider, WorldSpaceUi 3D tilted cockpit raycast (LWC), and UiContext end-to-end.
// Audit 2026-12 regressions: Timeline looping / pingPong / negative speed / zero duration / large dt / seek /
// re-entrant event callbacks / re-sorting, springs & StateTransition opacity visible end to end
// (animation -> computedOpacity -> DrawList), asymmetric pose overrides, entry compaction, UiContext input
// (TextInput keys, Toggle, Dropdown, Slider, drop vs click), reducedMotion, dt sanitizing, re-entrant callbacks.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cyskalyr/core/Constants.h>
#include <cyskalyr/core/Math.h>
#include <cyskalyr/linear/Quat.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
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
    // Normal explicitly drives translation/scale back to identity (neutral values alone are not an override:
    // the spring above left scale.x at 1.25).
    cfg.poses[static_cast<usize>(UiVisualState::Normal)] = {
        true, {0, 0}, {1.0f, 1.0f}, 1.0f, false, {}, true, Name("fresnelGlow"), 0.5f, true, true, false};
    cfg.poses[static_cast<usize>(UiVisualState::Hovered)] = {
        true, {0, -4.0f}, {1.1f, 1.1f}, 1.0f, false, {}, true, Name("fresnelGlow"), 1.5f};
    cfg.poses[static_cast<usize>(UiVisualState::Pressed)] = {
        true, {0, 2.0f}, {0.95f, 0.95f}, 0.9f, false, {}, true, Name("fresnelGlow"), 2.0f};
    states.registerWidget(cfg);

    states.tick(0.016f, tree); // initializes to Normal
    CHECK(approx(tree.get(btn)->material.getScalar(Name("fresnelGlow")), 0.5f));
    CHECK(approx(tree.get(btn)->transform.scale.x, 1.0f));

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


// ---------------------------------------------------------------------------------------------------------------
// Timeline playback edge cases
// ---------------------------------------------------------------------------------------------------------------

struct EventLog {
    int count = 0;
    std::vector<cyvitryx::Name> names;
};

void logEvent(const cyvitryx::TimelineEvent& ev, void* user) {
    auto* log = static_cast<EventLog*>(user);
    ++log->count;
    log->names.push_back(ev.eventName);
}

cyvitryx::UiTimeline makeTranslateTimeline(cyvitryx::WidgetId target, cyvitryx::f32 duration, cyvitryx::f32 from,
                                           cyvitryx::f32 to) {
    using namespace cyvitryx;
    UiTimeline tl;
    tl.durationSec = duration;
    TimelineTrack track{target, TimelineProperty::TranslateX, {}, {}};
    track.keyframes.push_back(TimelineKeyframe::scalar(0.0f, from, CubicBezierCurve::linear()));
    track.keyframes.push_back(TimelineKeyframe::scalar(duration > 0.0f ? duration : 1.0f, to, CubicBezierCurve::linear()));
    tl.tracks.push_back(track);
    return tl;
}

void testTimelinePlaybackModes() {
    using namespace cyvitryx;
    WidgetTree tree;
    const WidgetId w = widgets::createPanel(tree, tree.root(), "Animated");
    const auto tx = [&]() { return tree.get(w)->transform.translation.x; };

    // Looping: fmod wrapping and bounded event dispatch on a huge dt.
    {
        UiTimelinePlayer player;
        EventLog log;
        player.setEventCallback(&logEvent, &log);
        UiTimeline tl = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        tl.looping = true;
        tl.events.push_back({0.5f, Name("Mid"), {}, w, 1.0f, 1.0f});
        const TimelineId id = player.addTimeline(std::move(tl));
        player.play(id, true);
        player.tick(0.6f, tree);
        CHECK(approx(player.get(id)->currentTime, 0.6f, 1e-4f));
        CHECK(log.count == 1);
        player.tick(0.6f, tree); // wraps: 1.2 -> 0.2 (fmod, not reset to 0)
        CHECK(approx(player.get(id)->currentTime, 0.2f, 1e-4f));
        CHECK(approx(tx(), 20.0f, 1e-2f));
        CHECK(log.count == 1);
        log.count = 0;
        player.tick(10.25f, tree); // 0.2 + 10.25 -> 0.45 ; ten cycles skipped
        CHECK(approx(player.get(id)->currentTime, 0.45f, 1e-3f));
        CHECK(log.count >= 1 && log.count <= static_cast<int>(UiTimelinePlayer::kMaxEventCyclesPerTick));
        CHECK(player.activeTimelineCount() == 1);
    }

    // Non-looping pingPong: one round trip then stop at the start.
    {
        UiTimelinePlayer player;
        UiTimeline tl = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        tl.pingPong = true;
        const TimelineId id = player.addTimeline(std::move(tl));
        player.play(id, true);
        player.tick(0.75f, tree);
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        player.tick(0.5f, tree); // reaches 1.0 then bounces back by 0.25
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        CHECK(player.get(id)->reverseDir);
        player.tick(1.0f, tree);
        CHECK(!player.get(id)->playing);
        CHECK(approx(player.get(id)->currentTime, 0.0f, 1e-5f));
        CHECK(approx(tx(), 0.0f, 1e-3f));
    }

    // Looping pingPong with an overshooting step.
    {
        UiTimelinePlayer player;
        UiTimeline tl = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        tl.pingPong = true;
        tl.looping = true;
        const TimelineId id = player.addTimeline(std::move(tl));
        player.play(id, true);
        player.tick(2.5f, tree); // 0 -> 1 -> 0 -> 0.5 (forward again)
        CHECK(approx(player.get(id)->currentTime, 0.5f, 1e-4f));
        CHECK(!player.get(id)->reverseDir);
        CHECK(player.get(id)->playing);
    }

    // Negative speed is symmetric: looping and pingPong keep running instead of sticking at 0.
    {
        UiTimelinePlayer player;
        UiTimeline tl = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        tl.looping = true;
        tl.playbackSpeed = -1.0f;
        const TimelineId id = player.addTimeline(std::move(tl));
        player.play(id, true);
        CHECK(approx(player.get(id)->currentTime, 1.0f, 1e-6f)); // reset to the end when playing backwards
        player.tick(0.25f, tree);
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        player.tick(1.0f, tree);
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        CHECK(player.get(id)->playing);

        UiTimeline pp = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        pp.looping = true;
        pp.pingPong = true;
        pp.playbackSpeed = -2.0f;
        const TimelineId ppId = player.addTimeline(std::move(pp));
        player.play(ppId, true);
        player.tick(0.625f, tree); // 1.25 timeline seconds: 1 -> 0 then bounce to 0.25
        CHECK(approx(player.get(ppId)->currentTime, 0.25f, 1e-4f));
        CHECK(player.get(ppId)->playing);
    }

    // Backwards non-looping timeline: addTimeline(playing) and stop() start from durationSec, so
    // stop() + play() replays it instead of ending immediately.
    {
        UiTimelinePlayer player;
        UiTimeline tl = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
        tl.playbackSpeed = -1.0f;
        tl.playing = true;
        const TimelineId id = player.addTimeline(std::move(tl));
        CHECK(approx(player.get(id)->currentTime, 1.0f, 1e-6f));
        player.tick(0.25f, tree);
        CHECK(player.get(id)->playing);
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        player.stop(id);
        CHECK(!player.get(id)->playing);
        CHECK(approx(player.get(id)->currentTime, 1.0f, 1e-6f));
        player.play(id);
        player.tick(0.25f, tree);
        CHECK(player.get(id)->playing);
        CHECK(approx(player.get(id)->currentTime, 0.75f, 1e-4f));
        CHECK(approx(tx(), 75.0f, 1e-2f));
    }

    // Zero / NaN duration: end state applied immediately, timeline stops.
    {
        UiTimelinePlayer player;
        UiTimeline tl = makeTranslateTimeline(w, 0.0f, -50.0f, 30.0f);
        const TimelineId id = player.addTimeline(std::move(tl));
        player.play(id, true);
        player.tick(1.0f / 60.0f, tree);
        CHECK(!player.get(id)->playing);
        CHECK(approx(tx(), 30.0f, 1e-4f));

        UiTimeline nanTl = makeTranslateTimeline(w, 1.0f, 0.0f, 10.0f);
        nanTl.durationSec = std::numeric_limits<f32>::quiet_NaN();
        const TimelineId nanId = player.addTimeline(std::move(nanTl));
        player.play(nanId, true);
        player.tick(1.0f / 60.0f, tree);
        CHECK(player.activeTimelineCount() == 0);
    }

    // seek + invalid dt
    {
        UiTimelinePlayer player;
        const TimelineId id = player.addTimeline(makeTranslateTimeline(w, 2.0f, 0.0f, 100.0f));
        player.seek(id, 1.0f, tree);
        CHECK(approx(tx(), 50.0f, 1e-3f));
        player.seek(id, 10.0f, tree);
        CHECK(approx(player.get(id)->currentTime, 2.0f, 1e-6f));
        player.seek(id, std::numeric_limits<f32>::quiet_NaN(), tree);
        CHECK(approx(player.get(id)->currentTime, 0.0f, 1e-6f));
        player.play(id, true);
        player.tick(std::numeric_limits<f32>::quiet_NaN(), tree);
        player.tick(-1.0f, tree);
        CHECK(approx(player.get(id)->currentTime, 0.0f, 1e-6f));
    }

    // Keyframes edited through get() are re-sorted (stable) before the next evaluation.
    {
        UiTimelinePlayer player;
        const TimelineId id = player.addTimeline(makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f));
        UiTimeline* tl = player.get(id);
        tl->tracks[0].keyframes.push_back(TimelineKeyframe::scalar(0.5f, 7.0f, CubicBezierCurve::linear()));
        tl->tracks[0].keyframes.push_back(TimelineKeyframe::scalar(0.5f, 9.0f, CubicBezierCurve::linear()));
        player.seek(id, 0.25f, tree);
        const auto& kf = player.get(id)->tracks[0].keyframes;
        CHECK(kf.size() == 4 && approx(kf[1].value.x, 7.0f) && approx(kf[2].value.x, 9.0f)); // stable order
        CHECK(approx(tx(), 3.5f, 1e-3f)); // 0 -> 7 over [0, 0.5]
    }
}

struct ReentrantTimelineState {
    cyvitryx::UiTimelinePlayer* player = nullptr;
    cyvitryx::WidgetTree* tree = nullptr;
    cyvitryx::TimelineId self{};
    cyvitryx::TimelineId spawned{};
    int calls = 0;
};

void reentrantTimelineCallback(const cyvitryx::TimelineEvent&, void* user) {
    using namespace cyvitryx;
    auto* st = static_cast<ReentrantTimelineState*>(user);
    ++st->calls;
    // Mutating the player from an event callback used to invalidate the timeline being iterated.
    st->player->removeTimeline(st->self);
    for (int i = 0; i < 64; ++i) { // force SlotMap growth (reallocation)
        const TimelineId id = st->player->addTimeline(UiTimeline{});
        if (i == 0) st->spawned = id;
    }
    st->player->tick(1.0f, *st->tree); // nested tick: ignored
}

void testTimelineReentrantCallbacks() {
    using namespace cyvitryx;
    WidgetTree tree;
    const WidgetId w = widgets::createPanel(tree, tree.root(), "Reentrant");
    UiTimelinePlayer player;
    ReentrantTimelineState st{&player, &tree, {}, {}, 0};
    player.setEventCallback(&reentrantTimelineCallback, &st);

    UiTimeline a = makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f);
    a.events.push_back({0.1f, Name("Boom"), {}, w, 1.0f, 1.0f});
    a.events.push_back({0.2f, Name("Boom2"), {}, w, 1.0f, 1.0f});
    st.self = player.addTimeline(std::move(a));
    const TimelineId b = player.addTimeline(makeTranslateTimeline(w, 1.0f, 0.0f, 100.0f));
    player.play(st.self, true);
    player.play(b, true);
    player.tick(0.5f, tree);
    CHECK(st.calls == 2); // both queued events delivered after the update loop
    CHECK(player.get(st.self) == nullptr);
    CHECK(player.get(st.spawned) != nullptr);
    CHECK(player.get(b) != nullptr && approx(player.get(b)->currentTime, 0.5f, 1e-4f));
}

// ---------------------------------------------------------------------------------------------------------------
// Springs / StateTransition
// ---------------------------------------------------------------------------------------------------------------

const cyvitryx::gpu::GpuUiPrimitive* findPrimitiveByTag(const cyvitryx::UiDrawList& list, cyvitryx::u32 tag) {
    for (const auto& prim : list.primitives) {
        if (prim.flags0.w == tag && prim.meta0.x != cyvitryx::gpu::CYV_PRIM_BACKDROP_BLUR) {
            return &prim;
        }
    }
    return nullptr;
}

// Opacity as seen in the DrawList, robust to whether the builder bakes it in the fill alpha, params1.x or both.
float drawnOpacity(const cyvitryx::gpu::GpuUiPrimitive& prim, float fillAlpha) {
    const float fromFill = prim.fillColor.w / fillAlpha;
    const float fromParams = prim.params1.x;
    return fromFill < fromParams ? fromFill : fromParams;
}

cyvitryx::WidgetId makeCard(cyvitryx::UiContext& ctx, const char* name, cyvitryx::u32 tag) {
    using namespace cyvitryx;
    const WidgetId id = widgets::createPanel(ctx.tree(), ctx.tree().root(), name);
    WidgetNode* n = ctx.tree().get(id);
    n->layout.anchor = AnchorProps::topLeft(40.0f, 40.0f);
    n->layout.width = Length::px(200.0f);
    n->layout.height = Length::px(100.0f);
    n->inlineStyle.setBackground(Color{1.0f, 0.0f, 0.0f, 1.0f});
    n->userTag = tag;
    ctx.tree().markDirty(id, WidgetDirtyFlags::All);
    return id;
}

void testSpringOpacityEndToEndAndRetarget() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({640.0f, 360.0f, 1.0f, {}});
    const WidgetId card = makeCard(ctx, "FadeCard", 0xC0FFEEu);
    const WidgetId child = widgets::createPanel(ctx.tree(), card, "Child");
    ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->computedOpacity, 1.0f));

    CHECK(ctx.springs().setTarget(card, SpringProperty::Opacity, 1.0f, 0.5f, 40.0f));
    for (int i = 0; i < 90; ++i) {
        ctx.update(1.0f / 60.0f);
    }
    CHECK(approx(ctx.tree().get(card)->computedOpacity, 0.5f, 1e-3f));
    CHECK(approx(ctx.tree().get(child)->computedOpacity, 0.5f, 1e-3f)); // inherited by the subtree
    UiDrawList list;
    ctx.buildDrawList(list);
    const gpu::GpuUiPrimitive* prim = findPrimitiveByTag(list, 0xC0FFEEu);
    CHECK(prim != nullptr);
    if (prim) {
        CHECK(approx(drawnOpacity(*prim, 1.0f), 0.5f, 1e-2f));
    }

    // Retargeting a settled spring restarts from the caller's current value (not the stale one).
    WidgetTree& tree = ctx.tree();
    SpringAnimator springs;
    const WidgetId btn = widgets::createButton(tree, tree.root(), "Retarget", "RetargetBtn");
    CHECK(springs.setTarget(btn, SpringProperty::ScaleX, 1.0f, 1.25f, 30.0f));
    for (int i = 0; i < 120; ++i) springs.tick(1.0f / 60.0f, tree);
    CHECK(springs.activeCount() == 0);
    tree.get(btn)->transform.scale.x = 2.0f; // changed elsewhere meanwhile
    CHECK(springs.setTarget(btn, SpringProperty::ScaleX, 2.0f, 1.0f, 30.0f));
    springs.tick(1.0f / 60.0f, tree);
    CHECK(tree.get(btn)->transform.scale.x > 1.5f);

    // Invalid parameters are rejected instead of creating a spring that never settles.
    const usize tracked = springs.trackedCount();
    CHECK(!springs.setTarget(btn, SpringProperty::ScaleY, 1.0f, 2.0f, 0.0f));
    CHECK(!springs.setTarget(btn, SpringProperty::ScaleY, 1.0f, 2.0f, -3.0f));
    CHECK(!springs.setTarget(btn, SpringProperty::ScaleY, 1.0f, 2.0f, std::numeric_limits<f32>::quiet_NaN()));
    CHECK(!springs.setTarget(btn, SpringProperty::ScaleY, std::numeric_limits<f32>::infinity(), 2.0f, 10.0f));
    CHECK(springs.trackedCount() == tracked);
    f32 v = 1.0f;
    f32 vel = 0.0f;
    const CriticallyDampedSpring degenerate{0.0f, 1e-4f};
    CHECK(degenerate.stepScalar(v, vel, 3.0f, 1.0f / 60.0f)); // snaps, converged
    CHECK(approx(v, 3.0f));

    // Entries of destroyed widgets are compacted.
    const WidgetId doomed = widgets::createPanel(tree, tree.root(), "Doomed");
    CHECK(springs.setTarget(doomed, SpringProperty::TranslateX, 0.0f, 10.0f, 10.0f));
    CHECK(springs.setTarget(doomed, SpringProperty::TranslateY, 0.0f, 10.0f, 10.0f));
    const usize before = springs.trackedCount();
    CHECK(tree.destroyWidget(doomed).ok());
    springs.tick(1.0f / 60.0f, tree);
    CHECK(springs.trackedCount() == before - 2);
    CHECK(springs.setTarget(btn, SpringProperty::ScaleX, 1.0f, 1.1f, 30.0f)); // index map still consistent
    CHECK(springs.activeCount() == 1);
}

void testStateTransitionOverridesAndCompaction() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({640.0f, 360.0f, 1.0f, {}});

    // Style sheet background (no inline background): returning from Hovered must give it back, not transparent.
    StyleRule rule{};
    rule.selector = Name("card");
    rule.baseProps.setBackground(Color{0.0f, 1.0f, 0.0f, 1.0f});
    ctx.theme().styleSheet().addRule(rule);
    const WidgetId card = widgets::createPanel(ctx.tree(), ctx.tree().root(), "SheetCard");
    {
        WidgetNode* n = ctx.tree().get(card);
        n->layout.anchor = AnchorProps::topLeft(10.0f, 10.0f);
        n->layout.width = Length::px(100.0f);
        n->layout.height = Length::px(50.0f);
        n->styleClasses.push_back(Name("card"));
        n->userTag = 0xCA4Du;
    }
    ctx.tree().markDirty(card, WidgetDirtyFlags::All);

    StateTransitionConfig cfg{};
    cfg.widget = card;
    cfg.durationSec = 0.2f;
    cfg.curve = CubicBezierCurve::linear();
    cfg.poses[static_cast<usize>(UiVisualState::Normal)].enabled = true;
    StatePose& hovered = cfg.poses[static_cast<usize>(UiVisualState::Hovered)];
    hovered.enabled = true;
    hovered.overrideBackground = true;
    hovered.backgroundColor = Color{1.0f, 0.0f, 0.0f, 1.0f};
    StatePose& pressed = cfg.poses[static_cast<usize>(UiVisualState::Pressed)];
    pressed.enabled = true;
    pressed.opacity = 0.4f;
    ctx.stateTransitions().registerWidget(cfg);
    ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->resolvedStyle.backgroundColor.g, 1.0f));

    ctx.tree().get(card)->state |= UiStateFlags::Hovered;
    for (int i = 0; i < 20; ++i) ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->resolvedStyle.backgroundColor.r, 1.0f, 1e-3f));

    ctx.tree().get(card)->state = UiStateFlags::None;
    ctx.update(0.1f); // halfway back: blend red -> green, never towards transparent
    const Color mid = ctx.tree().get(card)->resolvedStyle.backgroundColor;
    CHECK(mid.a > 0.99f);
    CHECK(mid.r > 0.2f && mid.g > 0.2f);
    for (int i = 0; i < 20; ++i) ctx.update(1.0f / 60.0f);
    const WidgetNode* n = ctx.tree().get(card);
    CHECK(!cysokl::hasAny(n->inlineStyle.mask, StylePropBit::BackgroundColor)); // override removed
    CHECK(approx(n->resolvedStyle.backgroundColor.g, 1.0f) && approx(n->resolvedStyle.backgroundColor.r, 0.0f));
    CHECK(approx(n->transform.scale.x, 1.0f)); // never touched (no pose drives scale)

    // Opacity pose visible end to end, then released back to the cascade.
    ctx.tree().get(card)->state |= UiStateFlags::Pressed;
    for (int i = 0; i < 20; ++i) ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->computedOpacity, 0.4f, 1e-3f));
    UiDrawList list;
    ctx.buildDrawList(list);
    if (const gpu::GpuUiPrimitive* prim = findPrimitiveByTag(list, 0xCA4Du)) {
        CHECK(approx(drawnOpacity(*prim, 1.0f), 0.4f, 1e-2f));
    } else {
        CHECK(false && "pressed card primitive missing");
    }
    ctx.tree().get(card)->state = UiStateFlags::None;
    for (int i = 0; i < 20; ++i) ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->computedOpacity, 1.0f, 1e-4f));
    CHECK(!cysokl::hasAny(ctx.tree().get(card)->inlineStyle.mask, StylePropBit::Opacity));

    // Springs keep ownership of channels no pose drives.
    CHECK(ctx.springs().setTarget(card, SpringProperty::ScaleX, 1.0f, 1.5f, 40.0f));
    ctx.tree().get(card)->state |= UiStateFlags::Hovered;
    for (int i = 0; i < 60; ++i) ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.tree().get(card)->transform.scale.x, 1.5f, 1e-3f));

    // unregisterWidget restores, destroyed widgets are compacted.
    const WidgetId inlineCard = makeCard(ctx, "InlineCard", 0xBEEFu);
    StateTransitionConfig cfg2 = cfg;
    cfg2.widget = inlineCard;
    cfg2.poses[static_cast<usize>(UiVisualState::Hovered)].backgroundColor = Color{0.0f, 0.0f, 1.0f, 1.0f};
    ctx.stateTransitions().registerWidget(cfg2);
    ctx.tree().get(inlineCard)->state |= UiStateFlags::Hovered;
    ctx.update(1.0f / 60.0f);
    ctx.update(0.05f);
    CHECK(ctx.stateTransitions().trackedCount() == 2);
    ctx.stateTransitions().unregisterWidget(inlineCard, &ctx.tree());
    CHECK(ctx.stateTransitions().trackedCount() == 1);
    CHECK(approx(ctx.tree().get(inlineCard)->inlineStyle.backgroundColor.r, 1.0f)); // own inline red restored
    CHECK(cysokl::hasAny(ctx.tree().get(inlineCard)->inlineStyle.mask, StylePropBit::BackgroundColor));
    CHECK(ctx.tree().destroyWidget(card).ok());
    ctx.update(1.0f / 60.0f);
    CHECK(ctx.stateTransitions().trackedCount() == 0);
    CHECK(ctx.springs().trackedCount() == 0);
}

// ---------------------------------------------------------------------------------------------------------------
// UiContext input & runtime
// ---------------------------------------------------------------------------------------------------------------

cyvitryx::WidgetId place(cyvitryx::UiContext& ctx, cyvitryx::WidgetId id, float x, float y, float w, float h) {
    using namespace cyvitryx;
    WidgetNode* n = ctx.tree().get(id);
    n->layout.anchor = AnchorProps::topLeft(x, y);
    n->layout.width = Length::px(w);
    n->layout.height = Length::px(h);
    return id;
}

void testUiContextTextInputAndControls() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({800.0f, 600.0f, 1.0f, {}});
    WidgetTree& tree = ctx.tree();
    const WidgetId input = place(ctx, widgets::createTextInput(tree, tree.root(), "name"), 20, 20, 200, 30);
    const WidgetId other = place(ctx, widgets::createButton(tree, tree.root(), "Other", "Other"), 240, 20, 100, 30);
    const WidgetId toggle = place(ctx, widgets::createToggle(tree, tree.root(), false, "Sound"), 20, 80, 60, 30);
    const WidgetId dropdown = place(ctx, widgets::createDropdown(tree, tree.root()), 20, 140, 160, 30);
    widgets::dropdownAddOption(tree, dropdown, "Low");
    widgets::dropdownAddOption(tree, dropdown, "High");
    const WidgetId slider = place(ctx, widgets::createSlider(tree, tree.root(), 0.0f, 1.0f, 0.0f), 20, 200, 200, 20);
    ctx.update(1.0f / 60.0f);

    int clicks = 0;
    int toggles = 0;
    f32 lastValue = -1.0f;
    std::string lastText;
    ctx.setCallbacks({.onClick = [&](WidgetId) { ++clicks; },
                      .onValueChanged = [&](WidgetId, f32 v) { lastValue = v; },
                      .onToggleChanged = [&](WidgetId, bool) { ++toggles; },
                      .onTextChanged = [&](WidgetId, std::string_view t) { lastText = std::string(t); }});

    // TextInput: Left/Right/Home/End move the cursor (UTF-8 aware), Space never clicks, Enter submits a
    // single-line input (onClick) and inserts a new line in a multiline one.
    CHECK(ctx.focus().setFocus(tree, input));
    CHECK(ctx.pushInput(UiInputEvent::textCommit("h\xC3\xA9llo"))); // "héllo" = 6 bytes
    CHECK(lastText == "h\xC3\xA9llo");
    CHECK(tree.get(input)->payload.cursorPos == 6);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Left)));
    CHECK(ctx.focus().focusedWidget() == input);
    CHECK(tree.get(input)->payload.cursorPos == 5);
    for (int i = 0; i < 3; ++i) ctx.pushInput(UiInputEvent::keyDown(UiKey::Left));
    CHECK(tree.get(input)->payload.cursorPos == 1); // skipped both bytes of 'é'
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Right)));
    CHECK(tree.get(input)->payload.cursorPos == 3);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Home)));
    CHECK(tree.get(input)->payload.cursorPos == 0);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::End)));
    CHECK(tree.get(input)->payload.cursorPos == 6);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Space)));
    CHECK(clicks == 0);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Enter)));
    CHECK(clicks == 1);
    CHECK(tree.get(input)->payload.text == "h\xC3\xA9llo");
    CHECK(ctx.focus().focusedWidget() == input);
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Backspace)));
    CHECK(lastText == "h\xC3\xA9ll");
    tree.get(input)->payload.multiline = true;
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Enter)));
    CHECK(clicks == 1);
    CHECK(lastText == "h\xC3\xA9ll\n");
    tree.get(input)->payload.multiline = false;
    (void)other;

    // Gamepad Accept toggles a Toggle (shared activation path).
    CHECK(ctx.focus().setFocus(tree, toggle));
    CHECK(ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::Accept)));
    CHECK(tree.get(toggle)->payload.checked);
    CHECK(toggles == 1 && clicks == 2);

    // Keyboard Enter opens a Dropdown.
    CHECK(ctx.focus().setFocus(tree, dropdown));
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Enter)));
    CHECK(tree.get(dropdown)->payload.dropdownOpen);
    CHECK(ctx.pushInput(UiInputEvent::gamepadDown(UiGamepadButton::Accept)));
    CHECK(!tree.get(dropdown)->payload.dropdownOpen);

    // Slider pointer press + drag.
    CHECK(ctx.pushInput(UiInputEvent::pointerDown({170.0f, 210.0f})));
    CHECK(approx(lastValue, 0.75f, 1e-2f));
    CHECK(ctx.pushInput(UiInputEvent::pointerMove({70.0f, 210.0f})));
    CHECK(approx(lastValue, 0.25f, 1e-2f));
    ctx.pushInput(UiInputEvent::pointerUp({70.0f, 210.0f}));
    CHECK(approx(tree.get(slider)->payload.value, 0.25f, 1e-2f));
}

void testUiContextReentrancyAndDrop() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({800.0f, 600.0f, 1.0f, {}});
    WidgetTree& tree = ctx.tree();
    const WidgetId btn = place(ctx, widgets::createButton(tree, tree.root(), "Go", "Go"), 20, 20, 120, 40);
    ctx.update(1.0f / 60.0f);

    // onClick replacing the callbacks destroys the std::function that is running: it must have been copied.
    std::string seen;
    const std::string payload(256, 'x'); // heap-allocated capture
    int replaced = 0;
    ctx.setCallbacks({.onClick = [&ctx, &seen, &replaced, payload](WidgetId) {
        ctx.setCallbacks({.onClick = [&replaced](WidgetId) { ++replaced; }});
        seen = payload; // reads the capture after the replacement
    }});
    CHECK(ctx.pushInput(UiInputEvent::pointerDown({50.0f, 40.0f})));
    CHECK(ctx.pushInput(UiInputEvent::pointerUp({50.0f, 40.0f})));
    CHECK(seen == payload);
    CHECK(ctx.focus().setFocus(tree, btn));
    CHECK(ctx.pushInput(UiInputEvent::keyDown(UiKey::Enter)));
    CHECK(replaced == 1);

    // A drag released over its own source widget is a drop, not a click.
    int clicks = 0;
    ctx.setCallbacks({.onClick = [&clicks](WidgetId) { ++clicks; }});
    tree.get(btn)->draggable = true;
    CHECK(ctx.pushInput(UiInputEvent::pointerDown({30.0f, 30.0f})));
    ctx.pushInput(UiInputEvent::pointerMove({60.0f, 45.0f}));
    const bool dragging = ctx.dragDrop().isDragging();
    CHECK(dragging);
    ctx.pushInput(UiInputEvent::pointerUp({60.0f, 45.0f}));
    CHECK(!dragging || clicks == 0);
    // A plain click (no threshold crossing) still clicks.
    CHECK(ctx.pushInput(UiInputEvent::pointerDown({30.0f, 30.0f})));
    ctx.pushInput(UiInputEvent::pointerUp({31.0f, 30.0f}));
    CHECK(clicks == 1);
}

void testUiContextTimeAndReducedMotion() {
    using namespace cyvitryx;
    UiContext ctx;
    ctx.setDisplayMetrics({800.0f, 600.0f, 1.0f, {}});
    WidgetTree& tree = ctx.tree();
    const WidgetId w = widgets::createPanel(tree, tree.root(), "Motion");

    // dt sanitizing: NaN / negative do not move time, huge dt is clamped.
    const TimelineId tl = ctx.timelines().addTimeline(makeTranslateTimeline(w, 10.0f, 0.0f, 100.0f));
    ctx.timelines().play(tl, true);
    ctx.update(std::numeric_limits<f32>::quiet_NaN());
    ctx.update(-1.0f);
    ctx.update(std::numeric_limits<f32>::infinity());
    CHECK(ctx.elapsedTime() == 0.0);
    CHECK(ctx.lastDeltaTime() == 0.0f);
    CHECK(approx(ctx.timelines().get(tl)->currentTime, 0.0f, 1e-6f));
    ctx.update(1000.0f);
    CHECK(approx(ctx.lastDeltaTime(), ctx.maxDeltaTime(), 1e-6f));
    CHECK(approx(ctx.timelines().get(tl)->currentTime, ctx.maxDeltaTime(), 1e-5f));
    CHECK(std::isfinite(tree.get(w)->transform.translation.x));

    // f64 elapsed time: many frames keep millisecond accuracy.
    UiContext longRun;
    for (int i = 0; i < 100000; ++i) longRun.update(1.0f / 60.0f);
    CHECK(std::fabs(longRun.elapsedTime() - 100000.0 / 60.0) < 0.05);

    // reducedMotion: finite animations jump to their end state, loops are frozen (never sped up).
    const TimelineId loop = ctx.timelines().addTimeline([&] {
        UiTimeline t = makeTranslateTimeline(w, 1.0f, 0.0f, 1.0f);
        t.looping = true;
        return t;
    }());
    ctx.timelines().seek(loop, 0.3f, tree);
    ctx.timelines().play(loop);
    const WidgetId springW = widgets::createPanel(tree, tree.root(), "SpringW");
    CHECK(ctx.springs().setTarget(springW, SpringProperty::ScaleY, 1.0f, 2.0f, 5.0f));
    AccessibilitySettings acc{};
    acc.reducedMotion = true;
    ctx.setAccessibility(acc);
    ctx.update(1.0f / 60.0f);
    CHECK(!ctx.timelines().get(tl)->playing);
    CHECK(approx(ctx.timelines().get(tl)->currentTime, 10.0f, 1e-4f));
    CHECK(approx(tree.get(w)->transform.translation.x, 100.0f, 1e-3f));
    CHECK(approx(ctx.timelines().get(loop)->currentTime, 0.3f, 1e-5f));
    CHECK(ctx.timelines().get(loop)->playing);
    CHECK(approx(tree.get(springW)->transform.scale.y, 2.0f, 1e-6f));
    CHECK(ctx.springs().activeCount() == 0);
    for (int i = 0; i < 10; ++i) ctx.update(1.0f / 60.0f);
    CHECK(approx(ctx.timelines().get(loop)->currentTime, 0.3f, 1e-5f));
}

} // namespace

int main() {
    testBezierAndTimelineWithShaderUniforms();
    testSpringsAndStateTransitions();
    testIrregularGridSpatialFocusAndPrompts();
    testWorldSpaceTiltedCockpitRaycast();
    testTimelinePlaybackModes();
    testTimelineReentrantCallbacks();
    testSpringOpacityEndToEndAndRetarget();
    testStateTransitionOverridesAndCompaction();
    testUiContextTextInputAndControls();
    testUiContextReentrancyAndDrop();
    testUiContextTimeAndReducedMotion();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx AnimationAndFocusRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx AnimationAndFocusRegression PASSED (all Jalon 3 checks OK)\n");
    return EXIT_SUCCESS;
}
