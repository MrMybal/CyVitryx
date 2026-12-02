// CyVitryx - tests/TextAndDocumentRegression.cpp
// Jalon 2 validation: FontAtlas SDF/MSDF (stb_truetype + fallback), RichText markup & word-wrap,
// Localization live switch, MVVM DataBinding, .cyui JSON <-> Binary round-trip, Templates, EditorApi.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace {

int gFailures = 0;

void check(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "[FAIL] TextAndDocumentRegression.cpp:%d: %s\n", line, expr);
        ++gFailures;
    }
}

bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

#define CHECK(expr) check((expr), #expr, __LINE__)

void testFontAtlasSdfAndMsdf() {
    using namespace cyvitryx;
    // 1. Procedural fallback MSDF atlas (always available on every OS)
    FontAtlas fallback;
    FontAtlasConfig cfg{};
    cfg.pixelHeight = 32.0f;
    cfg.pxRange = 4.0f;
    cfg.atlasWidth = 512;
    cfg.atlasHeight = 512;
    cfg.mode = AtlasMode::Msdf;
    fallback.buildFallbackAsciiAtlas(cfg);
    CHECK(fallback.isLoaded());
    CHECK(fallback.glyphCount() >= 95);
    const GlyphMetrics* gA = fallback.findGlyph('A');
    CHECK(gA != nullptr);
    CHECK(gA->uvRect.width > 0.0f && gA->uvRect.height > 0.0f);
    const Vec2 sz = fallback.measureText("CyVitryx HUD", 24.0f);
    CHECK(sz.x > 100.0f && sz.y >= 24.0f);

    // Verify non-zero SDF/MSDF pixel values inside glyph tile
    bool hasInside = false;
    bool hasOutside = false;
    for (u32 y = gA->atlasY; y < static_cast<u32>(gA->atlasY) + static_cast<u32>(gA->atlasH); ++y) {
        for (u32 x = gA->atlasX; x < static_cast<u32>(gA->atlasX) + static_cast<u32>(gA->atlasW); ++x) {
            const u8 v = fallback.rgbaPixels()[(static_cast<usize>(y) * fallback.atlasWidth() + x) * 4u];
            if (v > 180) hasInside = true;
            if (v < 70) hasOutside = true;
        }
    }
    CHECK(hasInside && hasOutside);

    // 2. Real TTF loading via vendored stb_truetype (Windows Arial if present)
    const char* winFont = "C:/Windows/Fonts/arial.ttf";
    if (std::filesystem::exists(winFont)) {
        FontAtlas realMsdf;
        FontAtlasConfig ttfCfg{};
        ttfCfg.pixelHeight = 28.0f;
        ttfCfg.pxRange = 4.0f;
        ttfCfg.atlasWidth = 512;
        ttfCfg.atlasHeight = 512;
        ttfCfg.mode = AtlasMode::Msdf;
        CHECK(realMsdf.loadFromFile(winFont, ttfCfg).ok());
        CHECK(realMsdf.glyphCount() >= 95);
        const GlyphMetrics* gM = realMsdf.findGlyph('M');
        CHECK(gM != nullptr && gM->atlasW > 0 && gM->atlasH > 0);

        FontAtlas realSdf;
        ttfCfg.mode = AtlasMode::Sdf;
        CHECK(realSdf.loadFromFile(winFont, ttfCfg).ok());
        CHECK(realSdf.findGlyph('W') != nullptr);
    }
}

void testRichTextAndWordWrap() {
    using namespace cyvitryx;
    FontAtlas atlas;
    atlas.buildFallbackAsciiAtlas();

    const RichTextDocument doc =
        parseRichText("HP: [color=#FF2244][b]120[/b][/color] [icon=heart] [wave]Shield Ready[/wave] [shake]ALERT[/shake]");
    CHECK(doc.plainText() == "HP: 120  Shield Ready ALERT");

    bool foundIcon = false;
    bool foundWave = false;
    bool foundShake = false;
    bool foundBold = false;
    for (const auto& r : doc.runs) {
        if (r.isIcon && r.iconName == "heart") foundIcon = true;
        if (r.effect == RichTextEffect::Wave) foundWave = true;
        if (r.effect == RichTextEffect::Shake) foundShake = true;
        if (cysokl::hasAny(r.style, RichTextStyleFlags::Bold)) foundBold = true;
    }
    CHECK(foundIcon && foundWave && foundShake && foundBold);

    // Word-wrap inside narrow 160px box must wrap onto multiple lines
    const RichTextLayoutResult lay0 = layoutRichText(doc, &atlas, 20.0f, 160.0f, 1.25f, 0.0f);
    const RichTextLayoutResult lay1 = layoutRichText(doc, &atlas, 20.0f, 160.0f, 1.25f, 0.35f);
    CHECK(lay0.lineCount >= 2);
    CHECK(lay0.glyphs.size() == lay1.glyphs.size());

    // Wave / Shake glyphs must move between t=0 and t=0.35
    bool animatedMoved = false;
    for (usize i = 0; i < lay0.glyphs.size(); ++i) {
        if (lay0.glyphs[i].effect == RichTextEffect::Wave || lay0.glyphs[i].effect == RichTextEffect::Shake) {
            if (!approx(lay0.glyphs[i].rect.y, lay1.glyphs[i].rect.y, 1e-4f) ||
                !approx(lay0.glyphs[i].rect.x, lay1.glyphs[i].rect.x, 1e-4f)) {
                animatedMoved = true;
                break;
            }
        }
    }
    CHECK(animatedMoved);
}

void testLocalizationLiveSwitch() {
    using namespace cyvitryx;
    LocalizationTable i18n;
    i18n.setFallbackLocale("en");
    i18n.setString("en", "hud.play", "Play Game");
    i18n.setString("en", "hud.welcome", "Welcome, {player}!");
    i18n.setString("fr", "hud.play", "Jouer");
    i18n.setString("fr", "hud.welcome", "Bienvenue, {player} !");

    WidgetTree tree;
    const WidgetId btn = widgets::createButton(tree, tree.root(), "", "PlayBtn");
    tree.get(btn)->payload.localizationKey = "hud.play";

    i18n.setActiveLocale("en");
    CHECK(i18n.applyToTree(tree) == 1);
    CHECK(tree.get(btn)->payload.text == "Play Game");

    i18n.setActiveLocale("fr");
    CHECK(i18n.applyToTree(tree) == 1);
    CHECK(tree.get(btn)->payload.text == "Jouer");

    const FormatArg args[] = {{"player", "CyberAlien"}};
    CHECK(i18n.format("hud.welcome", {args, 1}) == "Bienvenue, CyberAlien !");
}

void testMvvmDataBinding() {
    using namespace cyvitryx;
    Observable<int> score(100);
    int observed = 0;
    const SubscriptionId sub = score.subscribe([&](const int& v) { observed = v; }, true);
    CHECK(observed == 100);
    score.set(250);
    CHECK(observed == 250);
    CHECK(score.unsubscribe(sub));
    score.set(500);
    CHECK(observed == 250);

    WidgetTree tree;
    UiMaterialLibrary materials;
    const WidgetId hpLabel = widgets::createText(tree, tree.root(), "", 18.0f, "HpText");
    const WidgetId hpBar = widgets::createProgressBar(tree, tree.root(), 0.0f, "HpBar");
    tree.get(hpBar)->material = materials.instantiate(materials.liquidGaugeId());
    tree.get(hpBar)->hasCustomMaterial = true;

    DataContext vm;
    vm.bind({hpLabel, "player.hp", WidgetBindTarget::Text, "HP: {}", ""});
    vm.bind({hpBar, "player.hpRatio", WidgetBindTarget::NumericValue, "", ""});
    vm.bind({hpBar, "player.hpRatio", WidgetBindTarget::MaterialScalar, "", "fillRatio"});

    vm.setInt("player.hp", 82);
    vm.setFloat("player.hpRatio", 0.82);
    CHECK(vm.applyBindings(tree) == 3);
    CHECK(tree.get(hpLabel)->payload.text == "HP: 82");
    CHECK(approx(tree.get(hpBar)->payload.value, 0.82f));
    CHECK(approx(tree.get(hpBar)->material.getScalar(Name("fillRatio")), 0.82f));

    // Second apply with no mutations does 0 updates
    CHECK(vm.applyBindings(tree) == 0);
}

void testDocumentRoundTripJsonAndBinary() {
    using namespace cyvitryx;
    WidgetTree tree;
    UiMaterialLibrary materials;

    const WidgetId panel = widgets::createPanel(tree, tree.root(), "HudPanel");
    CHECK(tree.setIdKey(panel, "hud_panel").ok());
    tree.get(panel)->layout.width = Length::px(420.0f);
    tree.get(panel)->layout.height = Length::px(180.0f);
    tree.get(panel)->inlineStyle.setBackground({0.05f, 0.1f, 0.15f, 0.85f}).setCornerRadii(CornerRadii::all(10.0f));
    tree.get(panel)->material = materials.instantiate(materials.hologramId());
    tree.get(panel)->material.setScalar(Name("scanlineSpeed"), 4.25f);
    tree.get(panel)->hasCustomMaterial = true;

    const WidgetId lbl = widgets::createText(tree, panel, "System Online", 20.0f, "StatusLabel");
    CHECK(tree.setIdKey(lbl, "status_label").ok());
    tree.get(lbl)->payload.localizationKey = "hud.status";

    const UiDocument captured = captureDocument(tree, panel, &materials, "HudDoc");

    // 1. JSON encode -> decode round-trip
    JsonUiDocCodec jsonCodec;
    auto jsonRes = jsonCodec.encodeToString(captured);
    CHECK(jsonRes.ok());
    const std::string& jsonStr = jsonRes.value();
    CHECK(jsonStr.find("\"kind\": \"Panel\"") != std::string::npos);
    CHECK(jsonStr.find("\"scanlineSpeed\"") != std::string::npos);

    UiDocument fromJson;
    CHECK(jsonCodec.decodeFromString(jsonStr, fromJson).ok());
    CHECK(fromJson.name == "HudDoc");
    CHECK(fromJson.root.idKey == "hud_panel");
    CHECK(fromJson.root.materialName == "Hologram");
    CHECK(fromJson.root.children.size() == 1);
    CHECK(fromJson.root.children[0].text == "System Online");

    // 2. Binary encode -> decode round-trip + corruption detection
    BinaryUiDocCodec binCodec;
    std::vector<u8> binBytes;
    CHECK(binCodec.encode(fromJson, binBytes).ok());
    CHECK(binBytes.size() < jsonStr.size()); // binary is compact!

    UiDocument fromBin;
    CHECK(binCodec.decode({binBytes.data(), binBytes.size()}, fromBin).ok());
    CHECK(fromBin.root.idKey == "hud_panel");
    CHECK(fromBin.root.materialName == "Hologram");
    CHECK(fromBin.root.children.size() == 1);
    CHECK(fromBin.root.children[0].localizationKey == "hud.status");

    // Corrupt one byte -> XXH64 integrity check must reject
    binBytes.back() ^= 0xFFu;
    UiDocument corruptDoc;
    CHECK(binCodec.decode({binBytes.data(), binBytes.size()}, corruptDoc).failed());

    // 3. Instantiate binary document into a fresh WidgetTree
    WidgetTree rebuiltTree;
    auto instRes = instantiateDocument(fromBin, rebuiltTree, rebuiltTree.root(), &materials);
    CHECK(instRes.ok());
    const WidgetId rebuiltPanel = rebuiltTree.findByIdKey("hud_panel");
    const WidgetId rebuiltLbl = rebuiltTree.findByIdKey("status_label");
    CHECK(rebuiltPanel.isValid() && rebuiltLbl.isValid());
    CHECK(approx(rebuiltTree.get(rebuiltPanel)->material.getScalar(Name("scanlineSpeed")), 4.25f));
    CHECK(rebuiltTree.get(rebuiltLbl)->payload.text == "System Online");
}

void testTemplatesAndEditorApi() {
    using namespace cyvitryx;
    UiMaterialLibrary materials;
    UiTemplateRegistry registry;

    // Define a reusable Card prefab with title, icon, and "body_slot"
    UiTemplate card;
    card.name = "SkillCard";
    card.declaredSlots = {"body_slot"};
    card.blueprint.kind = WidgetKind::Panel;
    card.blueprint.name = "CardRoot";
    card.blueprint.idKey = "card";
    card.blueprint.width = Length::px(220.0f);
    card.blueprint.height = Length::px(140.0f);
    card.blueprint.materialName = "Hologram";

    UiDocNode titleNode{};
    titleNode.kind = WidgetKind::Text;
    titleNode.name = "Title";
    titleNode.idKey = "title";
    titleNode.text = "Default Title";
    card.blueprint.children.push_back(titleNode);

    UiDocNode bodySlot{};
    bodySlot.kind = WidgetKind::VBox;
    bodySlot.name = "BodySlot";
    bodySlot.idKey = "body_slot";
    card.blueprint.children.push_back(bodySlot);

    registry.registerTemplate(std::move(card));

    WidgetTree tree;
    UiDocNode extraBadge{};
    extraBadge.kind = WidgetKind::Text;
    extraBadge.name = "CooldownBadge";
    extraBadge.idKey = "badge";
    extraBadge.text = "3.5s";

    TemplateInstantiateParams params{};
    params.instanceIdPrefix = "skill1";
    params.propertyOverrides = {
        {"title", "text", BindingValue{std::string("Ion Cannon")}},
        {"card", "material.fresnelGlow", BindingValue{1.75}},
    };
    params.slotContents = {{"body_slot", extraBadge}};

    auto instRes = registry.instantiate("SkillCard", tree, tree.root(), params, &materials);
    CHECK(instRes.ok());
    const WidgetId cardW = tree.findByIdKey("skill1.card");
    const WidgetId titleW = tree.findByIdKey("skill1.title");
    const WidgetId badgeW = tree.findByIdKey("skill1.badge");
    CHECK(cardW.isValid() && titleW.isValid() && badgeW.isValid());
    CHECK(tree.get(titleW)->payload.text == "Ion Cannon");
    CHECK(tree.get(badgeW)->payload.text == "3.5s");
    CHECK(approx(tree.get(cardW)->material.getScalar(Name("fresnelGlow")), 1.75f));

    // EditorApi: Z-order hit-test, inspect, setProperty, layout gizmo, Hot-Reload
    const WidgetId overlay = widgets::createPanel(tree, tree.root(), "TopOverlay");
    tree.get(overlay)->layout.anchor = AnchorProps::topLeft(10.0f, 10.0f);
    tree.get(overlay)->layout.width = Length::px(100.0f);
    tree.get(overlay)->layout.height = Length::px(100.0f);
    tree.get(overlay)->layer = UiLayer::Overlay;
    tree.get(overlay)->zOrder = 5;

    LayoutEngine layout;
    layout.layout(tree, DisplayMetrics{1280.0f, 720.0f, 1.0f, {}});

    EditorApi editor;
    CHECK(editor.hitTest(tree, {50.0f, 50.0f}) == overlay); // Overlay beats Default layer card underneath
    CHECK(editor.hitTestAll(tree, {50.0f, 50.0f}).size() >= 2);

    const auto props = editor.inspectProperties(tree, cardW);
    CHECK(props.size() >= 15);
    CHECK(editor.setProperty(tree, cardW, "material.fresnelGlow", BindingValue{2.25}).ok());
    CHECK(approx(tree.get(cardW)->material.getScalar(Name("fresnelGlow")), 2.25f));

    const EditorLayoutGizmo gizmo = editor.computeLayoutGizmo(tree, cardW);
    CHECK(approx(gizmo.borderBox.width, 220.0f));

    // Hot-reload preserves selected widget by idKey!
    UiDocument editedDoc = captureDocument(tree, cardW, &materials, "LiveReload");
    editedDoc.root.children[0].text = "Ion Cannon MK-II";
    auto hrRes = editor.hotReload(tree, tree.root(), editedDoc, titleW, &materials);
    CHECK(hrRes.ok());
    CHECK(hrRes.value().revision == 1);
    CHECK(hrRes.value().restoredSelection.isValid());
    CHECK(tree.get(hrRes.value().restoredSelection)->payload.text == "Ion Cannon MK-II");
}

} // namespace

int main() {
    testFontAtlasSdfAndMsdf();
    testRichTextAndWordWrap();
    testLocalizationLiveSwitch();
    testMvvmDataBinding();
    testDocumentRoundTripJsonAndBinary();
    testTemplatesAndEditorApi();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx TextAndDocumentRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx TextAndDocumentRegression PASSED (all Jalon 2 checks OK)\n");
    return EXIT_SUCCESS;
}
