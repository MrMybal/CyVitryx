// CyVitryx - tests/TextAndDocumentRegression.cpp
// Jalon 2 validation: FontAtlas SDF/MSDF (stb_truetype + fallback), RichText markup & word-wrap,
// Localization live switch, MVVM DataBinding, .cyui JSON <-> Binary round-trip, Templates, EditorApi.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License
#include <cyvitryx/CyVitryx.h>

#include <cysokl/hash/Hash.h>
#include <cysokl/platform/Endian.h>

#include <clocale>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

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

// ---------------------------------------------------------------------------
// Audit 2026-12 — section 1 (document, binding, text) regressions and codec fuzzing
// ---------------------------------------------------------------------------

// Recomputes the XXH64 payload checksum so forged/mutated buffers reach the payload parser instead of being
// rejected by the integrity check (XXH64 is not a security boundary).
void fixBinaryChecksum(std::vector<cyvitryx::u8>& bytes) {
    if (bytes.size() < 16) return;
    const cyvitryx::u64 h = cysokl::xxh64(bytes.data() + 16, bytes.size() - 16);
    cysokl::storeLE<cyvitryx::u64>(bytes.data() + 8, h);
}

struct Lcg {
    cyvitryx::u64 state = 0x9E3779B97F4A7C15ull;
    cyvitryx::u32 next() {
        state = state * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<cyvitryx::u32>(state >> 33);
    }
    cyvitryx::u32 below(cyvitryx::u32 n) { return n == 0 ? 0 : next() % n; }
};

cyvitryx::UiDocument makeRichSampleDocument() {
    using namespace cyvitryx;
    UiDocument doc{};
    doc.name = "FuzzSeed";
    doc.root.kind = WidgetKind::Panel;
    doc.root.name = "Root";
    doc.root.idKey = "root";
    doc.root.styleClasses = {"card", "glass"};
    doc.root.width = Length::pct(50.0f);
    doc.root.height = Length::px(240.0f);
    doc.root.transform.translation = {12.5f, -3.25f};
    doc.root.transform.scale = {1.5f, 0.75f};
    doc.root.transform.rotationRad = 0.5f;
    doc.root.hasBackground = true;
    doc.root.backgroundColor = {0.1f, 0.2f, 0.3f, 0.9f};
    doc.root.materialName = "Hologram";
    doc.root.materialScalars = {{"scanlineSpeed", 4.25f}, {"glow", 0.5f}};
    doc.root.materialVecs = {{"tint", Vec4{0.1f, 0.2f, 0.3f, 1.0f}}};
    for (int i = 0; i < 3; ++i) {
        UiDocNode child{};
        child.kind = i == 0 ? WidgetKind::Text : WidgetKind::Button;
        child.name = "Child" + std::to_string(i);
        child.idKey = "child_" + std::to_string(i);
        child.text = "Label \"" + std::to_string(i) + "\"\n";
        child.hasFontSize = true;
        child.fontSize = 18.0f + static_cast<f32>(i);
        child.lineHeight = 1.4f;
        UiDocNode grandChild{};
        grandChild.kind = WidgetKind::Slider;
        grandChild.value = 0.25f * static_cast<f32>(i);
        child.children.push_back(grandChild);
        doc.root.children.push_back(child);
    }
    return doc;
}

// Linear chain of `depth` nested panels below the root.
cyvitryx::UiDocument makeChainDocument(cyvitryx::u32 depth) {
    using namespace cyvitryx;
    UiDocument doc{};
    UiDocNode* cur = &doc.root;
    for (u32 i = 0; i < depth; ++i) {
        cur->children.emplace_back();
        cur = &cur->children.back();
    }
    return doc;
}

void testJsonDepthLimitAndMalformedInput() {
    using namespace cyvitryx;
    JsonUiDocCodec json;
    UiDocument out;

    // 1. 100k '[' used to overflow the 1 MB stack in parseValue/parseArray.
    const std::string deepArrays(100000, '[');
    CHECK(json.decodeFromString(deepArrays, out).failed());
    std::string deepObjects;
    for (int i = 0; i < 50000; ++i) deepObjects += "{\"a\":";
    CHECK(json.decodeFromString(deepObjects, out).failed());
    // Balanced but too deep: still rejected without recursion blow-up.
    std::string balanced = std::string(5000, '[') + std::string(5000, ']');
    CHECK(json.decodeFromString(balanced, out).failed());

    // 2. Deep document nesting: kUiDocMaxDepth round-trips through both codecs, deeper documents are refused.
    const UiDocument okChain = makeChainDocument(kUiDocMaxDepth);
    auto okJson = json.encodeToString(okChain);
    CHECK(okJson.ok());
    if (okJson.ok()) {
        UiDocument back;
        CHECK(json.decodeFromString(okJson.value(), back).ok());
    }
    BinaryUiDocCodec bin;
    std::vector<u8> okBin;
    CHECK(bin.encode(okChain, okBin).ok());
    UiDocument backBin;
    CHECK(bin.decode({okBin.data(), okBin.size()}, backBin).ok());

    const UiDocument tooDeep = makeChainDocument(kUiDocMaxDepth + 1);
    CHECK(json.encodeToString(tooDeep).failed());
    std::vector<u8> tooDeepBin;
    CHECK(bin.encode(tooDeep, tooDeepBin).failed());
    WidgetTree tree;
    const usize before = tree.widgetCount();
    CHECK(instantiateDocument(tooDeep, tree).failed());
    CHECK(tree.widgetCount() == before);

    // 3. Assorted malformed inputs must fail cleanly.
    const char* malformed[] = {"", "{", "}", "[]", "{\"root\": }", "{\"root\": {\"kind\": \"Panel\"",
                               "{\"root\": {\"name\": \"\\x\"}}", "{\"root\": {\"name\": \"\\u12\"}}",
                               "{\"root\": {\"zOrder\": 01}}", "{\"root\": {\"zOrder\": +1}}",
                               "{\"root\": {\"zOrder\": 1.}}", "{\"root\": {\"zOrder\": -}}", "nul", "tru"};
    for (const char* m : malformed) {
        CHECK(json.decodeFromString(m, out).failed());
    }
}

void testBinaryCountAndDepthValidation() {
    using namespace cyvitryx;
    BinaryUiDocCodec bin;
    UiDocument empty{};
    empty.name.clear();
    empty.themeName.clear();
    std::vector<u8> base;
    CHECK(bin.encode(empty, base).ok());
    // Layout: header(16) + name(u32 0) + theme(u32 0) + root node ... + childCount(u32) at the very end.
    const usize nodeStart = 16 + 4 + 4;
    CHECK(base.size() > nodeStart + 4);

    // 1. Root child count forged to 0x00FFFFFF: previously resize() asked for ~8 GB before any validation.
    {
        std::vector<u8> forged = base;
        cysokl::storeLE<u32>(forged.data() + forged.size() - 4, 0x00FFFFFFu);
        fixBinaryChecksum(forged);
        UiDocument out;
        CHECK(bin.decode({forged.data(), forged.size()}, out).failed());
    }
    // 2. styleClasses count (after kind u16 + empty name + empty idKey) forged to UINT32_MAX.
    {
        std::vector<u8> forged = base;
        cysokl::storeLE<u32>(forged.data() + nodeStart + 2 + 4 + 4, 0xFFFFFFFFu);
        fixBinaryChecksum(forged);
        UiDocument out;
        CHECK(bin.decode({forged.data(), forged.size()}, out).failed());
    }
    // 3. Every u32-sized window overwritten with huge values (covers every count and string length field).
    for (usize off = 16; off + 4 <= base.size(); ++off) {
        for (const u32 huge : {0xFFFFFFFFu, 0x7FFFFFFFu, 0x00FFFFFFu}) {
            std::vector<u8> forged = base;
            cysokl::storeLE<u32>(forged.data() + off, huge);
            fixBinaryChecksum(forged);
            UiDocument out;
            (void)bin.decode({forged.data(), forged.size()}, out); // must neither crash nor over-allocate
        }
    }
    // 4. Forged deep nesting (5000 levels, valid checksum): rejected by the depth limit, no stack overflow.
    {
        const std::vector<u8> nodeBody(base.begin() + static_cast<std::ptrdiff_t>(nodeStart), base.end() - 4);
        auto buildChain = [&](u32 levels) {
            std::vector<u8> bytes(base.begin(), base.begin() + static_cast<std::ptrdiff_t>(nodeStart));
            for (u32 i = 0; i < levels; ++i) {
                bytes.insert(bytes.end(), nodeBody.begin(), nodeBody.end());
                const usize at = bytes.size();
                bytes.resize(at + 4);
                cysokl::storeLE<u32>(bytes.data() + at, 1u);
            }
            bytes.insert(bytes.end(), nodeBody.begin(), nodeBody.end());
            const usize at = bytes.size();
            bytes.resize(at + 4);
            cysokl::storeLE<u32>(bytes.data() + at, 0u);
            fixBinaryChecksum(bytes);
            return bytes;
        };
        const std::vector<u8> shallow = buildChain(100);
        UiDocument out;
        CHECK(bin.decode({shallow.data(), shallow.size()}, out).ok());
        const std::vector<u8> deep = buildChain(5000);
        CHECK(bin.decode({deep.data(), deep.size()}, out).failed());
    }
    // 5. Trailing garbage after a valid payload is rejected.
    {
        std::vector<u8> forged = base;
        forged.push_back(0u);
        fixBinaryChecksum(forged);
        UiDocument out;
        CHECK(bin.decode({forged.data(), forged.size()}, out).failed());
    }
}

void testCodecFuzzMutations() {
    using namespace cyvitryx;
    const UiDocument seed = makeRichSampleDocument();
    BinaryUiDocCodec bin;
    JsonUiDocCodec json;
    UiMaterialLibrary materials;
    std::vector<u8> binSeed;
    CHECK(bin.encode(seed, binSeed).ok());
    auto jsonSeedRes = json.encodeToString(seed);
    CHECK(jsonSeedRes.ok());
    const std::string jsonSeed = jsonSeedRes.ok() ? jsonSeedRes.value() : std::string{};

    // 1. Every truncation of the binary encoding (checksum recomputed so the payload parser is exercised).
    for (usize len = 0; len < binSeed.size(); ++len) {
        std::vector<u8> cut(binSeed.begin(), binSeed.begin() + static_cast<std::ptrdiff_t>(len));
        fixBinaryChecksum(cut);
        UiDocument out;
        CHECK(bin.decode({cut.data(), cut.size()}, out).failed());
    }
    // 2. Every truncation of the JSON encoding: must not crash (a few long prefixes are still valid JSON).
    for (usize len = 0; len < jsonSeed.size(); len += 3) {
        UiDocument out;
        (void)json.decodeFromString(std::string_view(jsonSeed.data(), len), out);
    }

    // 3. Random byte mutations (deterministic LCG). Successfully decoded documents are also instantiated.
    Lcg rng;
    u32 binDecoded = 0;
    for (int iter = 0; iter < 4000; ++iter) {
        std::vector<u8> m = binSeed;
        const u32 flips = 1 + rng.below(8);
        for (u32 f = 0; f < flips; ++f) {
            const usize at = 16 + rng.below(static_cast<u32>(m.size() - 16));
            m[at] = static_cast<u8>(rng.next());
        }
        fixBinaryChecksum(m);
        UiDocument out;
        if (bin.decode({m.data(), m.size()}, out).ok()) {
            ++binDecoded;
            WidgetTree tree;
            (void)instantiateDocument(out, tree, tree.root(), &materials);
        }
    }
    CHECK(binDecoded > 0); // most single-byte float mutations still decode

    static constexpr char kJsonNoise[] = "{}[]\",:\\0123456789eE+-.tfnu \n";
    for (int iter = 0; iter < 3000; ++iter) {
        std::string m = jsonSeed;
        const u32 flips = 1 + rng.below(6);
        for (u32 f = 0; f < flips; ++f) {
            const usize at = rng.below(static_cast<u32>(m.size()));
            m[at] = (rng.next() & 1u) ? kJsonNoise[rng.below(sizeof(kJsonNoise) - 1)] : static_cast<char>(rng.next());
        }
        UiDocument out;
        if (json.decodeFromString(m, out).ok()) {
            WidgetTree tree;
            (void)instantiateDocument(out, tree, tree.root(), &materials);
        }
    }
}

void testTransformRoundTripAndSchemaVersions() {
    using namespace cyvitryx;
    UiDocument doc = makeRichSampleDocument();
    doc.root.transform.pivot = {0.25f, 1.0f};
    doc.root.transform.rotationRad = 0.7853982f;
    doc.root.value = 1e-6f;          // previously written as "0.0"
    doc.root.minValue = 1234567.5f;  // previously written as "1234570"
    doc.root.maxValue = std::numeric_limits<f32>::infinity();
    doc.root.opacity = std::numeric_limits<f32>::quiet_NaN(); // previously written as "nan" (unreadable)
    doc.root.lineHeight = 1.6f;

    auto checkSame = [&](const UiDocument& back) {
        CHECK(back.schemaVersion == kUiDocSchemaVersion);
        CHECK(back.root.transform == doc.root.transform);
        CHECK(back.root.value == 1e-6f);
        CHECK(back.root.minValue == 1234567.5f);
        CHECK(std::isinf(back.root.maxValue) && back.root.maxValue > 0.0f);
        CHECK(std::isnan(back.root.opacity));
        CHECK(back.root.lineHeight == 1.6f);
        CHECK(back.root.width == Length::pct(50.0f));
        CHECK(back.root.children.size() == 3);
        if (back.root.children.size() == 3) {
            CHECK(back.root.children[1].text == doc.root.children[1].text);
            CHECK(back.root.children[2].lineHeight == 1.4f);
            CHECK(back.root.children[2].children.size() == 1);
        }
    };

    JsonUiDocCodec json;
    auto jsonRes = json.encodeToString(doc);
    CHECK(jsonRes.ok());
    if (jsonRes.ok()) {
        CHECK(jsonRes.value().find("\"transform\"") != std::string::npos);
        CHECK(jsonRes.value().find("nan") == std::string::npos);
        UiDocument back;
        CHECK(json.decodeFromString(jsonRes.value(), back).ok());
        checkSame(back);
    }
    BinaryUiDocCodec bin;
    std::vector<u8> bytes;
    CHECK(bin.encode(doc, bytes).ok());
    UiDocument backBin;
    CHECK(bin.decode({bytes.data(), bytes.size()}, backBin).ok());
    checkSame(backBin);

    // Transform survives capture -> encode -> decode -> instantiate.
    WidgetTree tree;
    UiMaterialLibrary materials;
    const WidgetId panel = widgets::createPanel(tree, tree.root(), "Spin");
    tree.get(panel)->transform.rotationRad = 1.25f;
    tree.get(panel)->transform.scale = {2.0f, 0.5f};
    tree.get(panel)->inlineStyle.setFont(FontId::invalid(), 22.0f, 1.75f);
    const UiDocument captured = captureDocument(tree, panel, &materials, "Spin");
    std::vector<u8> capBytes;
    CHECK(bin.encode(captured, capBytes).ok());
    UiDocument capBack;
    CHECK(bin.decode({capBytes.data(), capBytes.size()}, capBack).ok());
    WidgetTree rebuilt;
    auto inst = instantiateDocument(capBack, rebuilt, rebuilt.root(), &materials);
    CHECK(inst.ok());
    if (inst.ok()) {
        const WidgetNode* n = rebuilt.get(inst.value());
        CHECK(n && approx(n->transform.rotationRad, 1.25f) && approx(n->transform.scale.x, 2.0f));
        CHECK(n && approx(n->inlineStyle.fontSize, 22.0f) && approx(n->inlineStyle.lineHeight, 1.75f));
    }

    // Schema v1 files (no transform / lineHeight) are still readable: identity transform, default lineHeight.
    {
        const char* v1Json = "{\"schemaVersion\": 1, \"name\": \"Old\", \"themeName\": \"CyngineDark\", "
                             "\"root\": {\"kind\": \"Panel\", \"name\": \"R\", \"children\": []}}";
        UiDocument old;
        CHECK(json.decodeFromString(v1Json, old).ok());
        CHECK(old.root.transform.isIdentity() && old.root.lineHeight == 1.25f && old.name == "Old");

        UiDocument single{};
        single.root.transform.rotationRad = 3.0f;
        single.root.lineHeight = 2.0f;
        std::vector<u8> v2;
        CHECK(bin.encode(single, v2).ok());
        // v1 binary == v2 minus the 32-byte v2 block that precedes the (last) child count.
        std::vector<u8> v1(v2.begin(), v2.end() - 4 - 32);
        v1.insert(v1.end(), v2.end() - 4, v2.end());
        cysokl::storeLE<u32>(v1.data() + 4, 1u);
        fixBinaryChecksum(v1);
        UiDocument oldBin;
        CHECK(bin.decode({v1.data(), v1.size()}, oldBin).ok());
        CHECK(oldBin.root.transform.isIdentity() && oldBin.root.lineHeight == 1.25f);
        CHECK(oldBin.schemaVersion == kUiDocSchemaVersion);

        // Newer (or zero) schema versions are rejected by both codecs.
        std::vector<u8> future = v2;
        cysokl::storeLE<u32>(future.data() + 4, kUiDocSchemaVersion + 1);
        CHECK(bin.decode({future.data(), future.size()}, oldBin).failed());
        cysokl::storeLE<u32>(future.data() + 4, 0u);
        CHECK(bin.decode({future.data(), future.size()}, oldBin).failed());
        const std::string futureJson = "{\"schemaVersion\": " + std::to_string(kUiDocSchemaVersion + 1) +
                                       ", \"root\": {\"kind\": \"Panel\"}}";
        CHECK(json.decodeFromString(futureJson, old).failed());
    }
}

void testJsonEscapesAndLocaleIndependentFloats() {
    using namespace cyvitryx;
    JsonUiDocCodec json;

    // \uXXXX (incl. surrogate pairs), \b, \f decoded; UTF-8 BOM accepted.
    const std::string src = "\xEF\xBB\xBF{\"schemaVersion\": 2, \"root\": {\"kind\": \"Text\", "
                            "\"content\": {\"text\": \"caf\\u00e9 \\ud83d\\ude00 \\b\\f \\ud800x\"}}}";
    UiDocument doc;
    CHECK(json.decodeFromString(src, doc).ok());
    CHECK(doc.root.text == "caf\xC3\xA9 \xF0\x9F\x98\x80 \b\f \xEF\xBF\xBDx");

    // Control characters are escaped on write and round-trip exactly.
    UiDocument ctl{};
    ctl.root.text = std::string("a\x01" "b\x1F" "c\b\f\t\"\\", 10);
    auto enc = json.encodeToString(ctl);
    CHECK(enc.ok());
    if (enc.ok()) {
        CHECK(enc.value().find("\\u0001") != std::string::npos);
        CHECK(enc.value().find('\x01') == std::string::npos);
        UiDocument back;
        CHECK(json.decodeFromString(enc.value(), back).ok());
        CHECK(back.root.text == ctl.root.text);
    }

    // Under a decimal-comma locale the codec and bindings must keep writing '.'.
    const char* frLocale = std::setlocale(LC_ALL, "fr-FR");
    if (!frLocale) frLocale = std::setlocale(LC_ALL, "French_France.1252");
    UiDocument num{};
    num.root.flexGrow = 1.5f;
    auto numEnc = json.encodeToString(num);
    CHECK(numEnc.ok());
    if (numEnc.ok()) {
        CHECK(numEnc.value().find("\"grow\": 1.5") != std::string::npos);
        UiDocument back;
        CHECK(json.decodeFromString(numEnc.value(), back).ok());
        CHECK(back.root.flexGrow == 1.5f);
    }
    CHECK(bindingValueToString(BindingValue{1.5}) == "1.5");
    std::setlocale(LC_ALL, "C");
}

void testJsonIntegerAndEnumRanges() {
    using namespace cyvitryx;
    JsonUiDocCodec json;
    // Out-of-range integers / enums used to be static_cast from double (UB); they now fall back to defaults.
    const char* src = "{\"schemaVersion\": 2, \"root\": {\"kind\": \"Panel\", \"layer\": -1, \"zOrder\": 1e20, "
                      "\"layout\": {\"mode\": 99, \"w\": {\"v\": 5, \"u\": 200}, \"dir\": 1e300, \"justify\": -3, "
                      "\"align\": 2.5, \"gridCols\": 70000}, \"style\": {\"vis\": 7}}}";
    UiDocument doc;
    CHECK(json.decodeFromString(src, doc).ok());
    const UiDocNode defaults{};
    CHECK(doc.root.layer == defaults.layer);
    CHECK(doc.root.zOrder == defaults.zOrder);
    CHECK(doc.root.layoutMode == defaults.layoutMode);
    CHECK(doc.root.width.unit == LengthUnit::Auto && doc.root.width.value == 5.0f);
    CHECK(doc.root.flexDirection == defaults.flexDirection);
    CHECK(doc.root.justify == defaults.justify);
    CHECK(doc.root.alignItems == AlignItems::Center); // 2.5 truncates to a valid value
    CHECK(doc.root.gridAutoColumns == defaults.gridAutoColumns);
    CHECK(doc.root.visibility == Visibility::Visible);

    // Unknown binary enum values are rejected (corrupt payload).
    BinaryUiDocCodec bin;
    UiDocument good{};
    good.name.clear();
    good.themeName.clear();
    std::vector<u8> bytes;
    CHECK(bin.encode(good, bytes).ok());
    cysokl::storeLE<u16>(bytes.data() + 24, 0x7FFFu); // root WidgetKind
    fixBinaryChecksum(bytes);
    UiDocument out;
    CHECK(bin.decode({bytes.data(), bytes.size()}, out).failed());
}

void testObservableReentrancy() {
    using namespace cyvitryx;
    Observable<int> obs(0);
    int selfCalls = 0;
    SubscriptionId selfId = 0;
    selfId = obs.subscribe([&](const int&) {
        ++selfCalls;
        CHECK(obs.unsubscribe(selfId)); // unsubscribing the running listener used to invalidate the iterator
    });
    int victimCalls = 0;
    SubscriptionId victimId = 0;
    obs.subscribe([&](const int&) { obs.unsubscribe(victimId); });
    victimId = obs.subscribe([&](const int&) { ++victimCalls; });
    int addedCalls = 0;
    obs.subscribe([&](const int& v) {
        // Growing the listener vector while it is being iterated used to free the running std::function.
        for (int k = 0; k < 64; ++k) {
            obs.subscribe([&](const int&) { ++addedCalls; });
        }
        if (v < 3) obs.set(v + 1); // nested dispatch
    });
    obs.set(1);
    CHECK(selfCalls == 1);
    CHECK(victimCalls == 0);
    CHECK(addedCalls == 0); // listeners added during a dispatch are not invoked by it
    CHECK(obs.get() == 3);
    CHECK(obs.subscriberCount() == 2 + 3 * 64);
    obs.set(10);
    CHECK(addedCalls == 3 * 64);
    CHECK(selfCalls == 1 && victimCalls == 0);

    // subscribe(..., invokeImmediately) from inside a dispatch.
    Observable<int> o2(5);
    int immediate = 0;
    o2.subscribe([&](const int&) {
        if (immediate == 0) o2.subscribe([&](const int& v) { immediate = v; }, true);
    });
    o2.set(6);
    CHECK(immediate == 6);
    CHECK(o2.subscriberCount() == 2);
}

void testDataBindingIndexDedupeAndPurge() {
    using namespace cyvitryx;
    WidgetTree tree;
    DataContext vm;
    const WidgetId a = widgets::createText(tree, tree.root(), "", 16.0f, "A");
    const WidgetId b = widgets::createText(tree, tree.root(), "", 16.0f, "B");
    vm.bind({a, "k", WidgetBindTarget::Text, "", ""});
    vm.bind({b, "k", WidgetBindTarget::Text, "v={}", ""});
    vm.bind({b, "other", WidgetBindTarget::Text, "", ""});
    // Many unrelated bindings: applying one dirty key must not depend on them (index key -> bindings).
    for (int i = 0; i < 2000; ++i) {
        vm.bind({a, "unused." + std::to_string(i), WidgetBindTarget::NumericValue, "", ""});
    }
    vm.setFloat("k", 1.0);
    vm.setFloat("k", 2.0);
    vm.setFloat("k", 0.001); // deduped: one application per binding
    CHECK(vm.applyBindings(tree) == 2); // "other"/"unused.*" have no value yet
    CHECK(tree.get(a)->payload.text == "0.001"); // "%.2f" used to print "0.00"
    CHECK(tree.get(b)->payload.text == "v=0.001");
    CHECK(vm.applyBindings(tree) == 0);

    vm.setFloat("unused.7", 3.0);
    CHECK(vm.applyBindings(tree) == 1);

    // Bindings to destroyed widgets are purged.
    CHECK(tree.destroyWidget(b).ok());
    vm.setFloat("k", 5.0);
    CHECK(vm.applyBindings(tree) == 1);
    CHECK(vm.bindingCount() == 1 + 2000);
    CHECK(tree.get(a)->payload.text == "5");

    vm.unbindWidget(a);
    CHECK(vm.bindingCount() == 0);
    vm.setFloat("k", 6.0);
    CHECK(vm.applyBindings(tree) == 0);

    CHECK(bindingValueToString(BindingValue{Vec2{1.5f, -2.0f}}) == "(1.5, -2)"); // used to be ""
    CHECK(bindingValueToString(BindingValue{82.0}) == "82");
    CHECK(bindingValueToString(BindingValue{0.82}) == "0.82");
}

void testStrictUtf8Decoding() {
    using namespace cyvitryx;
    auto decodeAll = [](std::string_view s) {
        std::vector<u32> cps;
        const char* p = s.data();
        const char* end = p + s.size();
        while (p < end) cps.push_back(FontAtlas::decodeUtf8(p, end));
        return cps;
    };
    constexpr u32 R = FontAtlas::kReplacementCodepoint;
    CHECK((decodeAll("\xC3\n") == std::vector<u32>{R, '\n'}));          // newline no longer swallowed
    CHECK((decodeAll("\xC0\xAF") == std::vector<u32>{R, R}));           // overlong '/'
    CHECK((decodeAll("\xE0\x80\xAF") == std::vector<u32>{R, R, R}));    // overlong 3-byte
    CHECK((decodeAll("\xED\xA0\x80") == std::vector<u32>{R, R, R}));    // UTF-16 surrogate
    CHECK((decodeAll("\xF4\x90\x80\x80") == std::vector<u32>{R, R, R, R})); // > U+10FFFF
    CHECK((decodeAll("\xE2\x82") == std::vector<u32>{R}));              // truncated at end
    CHECK((decodeAll("\xE2\x82" "A") == std::vector<u32>{R, 'A'}));
    CHECK((decodeAll("\x80" "A") == std::vector<u32>{R, 'A'}));         // stray continuation
    CHECK((decodeAll("caf\xC3\xA9 \xE2\x82\xAC \xF0\x9F\x98\x80") ==
           std::vector<u32>{'c', 'a', 'f', 0xE9u, ' ', 0x20ACu, ' ', 0x1F600u}));
}

void testFontValidationAndAtlasLimits() {
    using namespace cyvitryx;
    // Garbage / tiny buffers never reach stb_truetype unchecked.
    {
        FontAtlas atlas;
        const u8 ttcf[12] = {'t', 't', 'c', 'f', 0, 1, 0, 0, 0, 0, 0, 1};
        CHECK(atlas.loadFromMemory({ttcf, sizeof(ttcf)}).failed());
        const u8 sfnt[12] = {0, 1, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0, 0, 0}; // 65535 tables in a 12-byte buffer
        CHECK(atlas.loadFromMemory({sfnt, sizeof(sfnt)}).failed());
    }

    const char* winFont = "C:/Windows/Fonts/arial.ttf";
    if (!std::filesystem::exists(winFont)) {
        return;
    }
    std::vector<u8> font;
    {
        std::ifstream f(winFont, std::ios::binary);
        font.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    }
    CHECK(font.size() > 1024);
    FontAtlasConfig small{};
    small.pixelHeight = 16.0f;
    small.atlasWidth = 256;
    small.atlasHeight = 256;
    small.mode = AtlasMode::Sdf;
    small.firstCodepoint = 'A';
    small.lastCodepoint = 'D';

    // Truncations: every table directory / table bound is checked before stbtt_InitFont.
    for (const usize len : {usize{12}, usize{64}, usize{300}, usize{4096}, font.size() / 2}) {
        FontAtlas atlas;
        CHECK(atlas.loadFromMemory({font.data(), len}, small).failed());
    }
    // A table record whose length points past the buffer.
    {
        std::vector<u8> bad = font;
        cysokl::u32 numTables = (static_cast<u32>(bad[4]) << 8) | bad[5];
        CHECK(numTables > 0);
        const usize rec = 12 + 16 * (numTables - 1);
        bad[rec + 12] = 0x7F; // length high byte
        FontAtlas atlas;
        CHECK(atlas.loadFromMemory({bad.data(), bad.size()}, small).failed());
    }
    // Random corruption of the font headers and tables: must never crash (result may be ok or an error).
    {
        Lcg rng;
        for (int iter = 0; iter < 60; ++iter) {
            std::vector<u8> m = font;
            for (int f = 0; f < 16; ++f) {
                const usize at = (rng.next() & 1u) ? rng.below(1024) : rng.below(static_cast<u32>(m.size()));
                m[at] = static_cast<u8>(rng.next());
            }
            FontAtlas atlas;
            (void)atlas.loadFromMemory({m.data(), m.size()}, small);
        }
    }
    // lastCodepoint == UINT32_MAX terminates (used to loop forever), unmapped codepoints are skipped (no .notdef).
    {
        FontAtlas atlas;
        FontAtlasConfig cfg = small;
        cfg.firstCodepoint = 0x10FFF0u;
        cfg.lastCodepoint = 0xFFFFFFFFu;
        CHECK(atlas.loadFromMemory({font.data(), font.size()}, cfg).ok());
        CHECK(atlas.glyphCount() == 0);
        cfg.firstCodepoint = 0x3040u; // Hiragana: not in Arial
        cfg.lastCodepoint = 0x3050u;
        CHECK(atlas.loadFromMemory({font.data(), font.size()}, cfg).ok());
        CHECK(atlas.glyphCount() == 0);
    }
    // Atlas full is reported as an error instead of silently returning success with empty UVs.
    {
        FontAtlas atlas;
        FontAtlasConfig cfg{};
        cfg.pixelHeight = 32.0f;
        cfg.atlasWidth = 48;
        cfg.atlasHeight = 48;
        cfg.mode = AtlasMode::Sdf;
        CHECK(atlas.loadFromMemory({font.data(), font.size()}, cfg).failed());
        CHECK(atlas.findGlyph('A') != nullptr); // metrics kept for layout
    }
}

void testLocalizationAndRichTextHostileInput() {
    using namespace cyvitryx;
    LocalizationTable i18n;
    i18n.setString("en", "k", "v");
    // resolveString() owns its result: safe with temporaries and across later rehashes.
    const std::string missing = i18n.resolveString(std::string("missing.") + "key");
    CHECK(missing == "missing.key");
    const std::string kept = i18n.resolveString("k");
    for (int i = 0; i < 256; ++i) i18n.setString("en", "key" + std::to_string(i), "value");
    CHECK(kept == "v");
    CHECK(i18n.resolve("k") == "v");

    // 200k unclosed '{' / '[' (hostile chat): linear time, text preserved.
    const std::string braces(200000, '{');
    i18n.setString("en", "spam", braces);
    const FormatArg arg{"x", "y"};
    CHECK(i18n.format("spam", {&arg, 1}) == braces);
    const std::string brackets = std::string(200000, '[') + "x";
    const RichTextDocument spam = parseRichText(brackets);
    CHECK(spam.plainText() == brackets);

    // Mis-nested closing tags close the matching tag, not the top of the stack.
    const RichTextDocument nested = parseRichText("[b][i]x[/b]y[/i]z[wave][shake]s[/wave]t");
    CHECK(nested.runs.size() == 5);
    if (nested.runs.size() == 5) {
        CHECK(nested.runs[0].text == "x" && nested.runs[0].style == (RichTextStyleFlags::Bold | RichTextStyleFlags::Italic));
        CHECK(nested.runs[1].text == "y" && nested.runs[1].style == RichTextStyleFlags::Italic);
        CHECK(nested.runs[2].text == "z" && nested.runs[2].style == RichTextStyleFlags::None);
        CHECK(nested.runs[3].text == "s" && nested.runs[3].effect == RichTextEffect::Shake);
        CHECK(nested.runs[4].text == "t" && nested.runs[4].effect == RichTextEffect::Shake);
    }

    // A word split across runs ("[b]Hel[/b]lo") wraps as a whole.
    FontAtlas atlas;
    atlas.buildFallbackAsciiAtlas();
    const RichTextDocument split = parseRichText("aaaa [b]Hel[/b]lo");
    const RichTextLayoutResult lay = layoutRichText(split, &atlas, 20.0f, 100.0f);
    u32 helloLine = 0xFFFFFFFFu;
    bool sameLine = true;
    for (const auto& g : lay.glyphs) {
        if (g.codepoint == 'H' || g.codepoint == 'e' || g.codepoint == 'l' || g.codepoint == 'o') {
            if (helloLine == 0xFFFFFFFFu) helloLine = g.lineIndex;
            sameLine = sameLine && g.lineIndex == helloLine;
        }
    }
    CHECK(sameLine);
    CHECK(helloLine == 1);
}

void testEditorApiAndTemplateFixes() {
    using namespace cyvitryx;
    WidgetTree tree;
    const WidgetId panel = widgets::createPanel(tree, tree.root(), "Moved");
    tree.get(panel)->layout.anchor = AnchorProps::topLeft(100.0f, 100.0f);
    tree.get(panel)->layout.width = Length::px(50.0f);
    tree.get(panel)->layout.height = Length::px(50.0f);
    tree.get(panel)->layer = UiLayer::Overlay;
    LayoutEngine layout;
    layout.layout(tree, DisplayMetrics{1280.0f, 720.0f, 1.0f, {}});
    const Rect2f r = tree.get(panel)->layoutRect;

    EditorApi editor;
    const Vec2 inside{r.x + r.width * 0.5f, r.y + r.height * 0.5f};
    CHECK(editor.hitTest(tree, inside) == panel);
    // Translate by +300 px: the hit-test follows the rendered (transformed) widget.
    tree.get(panel)->transform.translation = {300.0f, 0.0f};
    CHECK(editor.hitTest(tree, inside) != panel);
    CHECK(editor.hitTest(tree, {inside.x + 300.0f, inside.y}) == panel);
    // Scale x2 about the center: a point just outside the layout rect is now inside the widget.
    tree.get(panel)->transform.translation = {0.0f, 0.0f};
    tree.get(panel)->transform.scale = {2.0f, 2.0f};
    CHECK(editor.hitTest(tree, {r.x - 10.0f, r.y - 10.0f}) == panel);
    const std::vector<WidgetId> scaledHits = editor.hitTestAll(tree, {r.x - 10.0f, r.y - 10.0f});
    CHECK(!scaledHits.empty() && scaledHits.front() == panel);
    tree.get(panel)->transform.scale = {0.0f, 0.0f}; // degenerate: covers nothing
    CHECK(editor.hitTest(tree, inside) != panel);
    tree.get(panel)->transform = Transform2D{};

    // Children inherit the parent's transform (world = parent * local), like the renderer.
    const WidgetId child = widgets::createPanel(tree, panel, "Child");
    tree.get(child)->layout.width = Length::px(10.0f);
    tree.get(child)->layout.height = Length::px(10.0f);
    tree.get(child)->layer = UiLayer::Overlay; // same layer as its parent: later tree order wins
    layout.layout(tree, DisplayMetrics{1280.0f, 720.0f, 1.0f, {}});
    const Rect2f cr = tree.get(child)->layoutRect;
    const Vec2 childCenter{cr.x + cr.width * 0.5f, cr.y + cr.height * 0.5f};
    CHECK(editor.hitTest(tree, childCenter) == child);
    tree.get(panel)->transform.translation = {0.0f, 200.0f};
    CHECK(editor.hitTest(tree, {childCenter.x, childCenter.y + 200.0f}) == child);
    CHECK(editor.hitTest(tree, childCenter) != child);
    tree.get(panel)->transform = Transform2D{};
    CHECK(tree.destroyWidget(child).ok());

    // Length units survive property edits.
    tree.get(panel)->layout.width = Length::pct(50.0f);
    CHECK(editor.setProperty(tree, panel, "width", BindingValue{30.0}).ok());
    CHECK(tree.get(panel)->layout.width == Length::pct(30.0f));
    CHECK(editor.setProperty(tree, panel, "heightUnit", BindingValue{std::string("fr")}).ok());
    CHECK(tree.get(panel)->layout.height == Length::fr(50.0f));
    CHECK(editor.setProperty(tree, panel, "widthUnit", BindingValue{std::string("bogus")}).failed());

    // hotReload with an invalid / stale parent no longer wipes the root.
    const usize before = tree.widgetCount();
    const UiDocument doc = makeRichSampleDocument();
    CHECK(editor.hotReload(tree, WidgetId{}, doc).failed());
    const WidgetId doomed = widgets::createPanel(tree, tree.root(), "Doomed");
    CHECK(tree.destroyWidget(doomed).ok());
    CHECK(editor.hotReload(tree, doomed, doc).failed());
    CHECK(tree.widgetCount() == before);
    CHECK(tree.isAlive(panel));

    // An empty template targetIdKey must not match the (idKey-less) blueprint root.
    UiTemplateRegistry registry;
    UiTemplate tmpl;
    tmpl.name = "Plain";
    tmpl.blueprint.kind = WidgetKind::Text;
    tmpl.blueprint.text = "original";
    registry.registerTemplate(tmpl);
    TemplateInstantiateParams params{};
    params.propertyOverrides = {{"", "text", BindingValue{std::string("hijacked")}}};
    auto inst = registry.instantiate("Plain", tree, tree.root(), params);
    CHECK(inst.ok());
    if (inst.ok()) {
        CHECK(tree.get(inst.value())->payload.text == "original");
    }
}

// Review 2026-12 (finding 1): only the cmap subtable stb_truetype selects is validated, so fonts that also carry
// a format 14 (Unicode Variation Sequences, encoding (0,5)) subtable load. Skipped when the fonts are absent.
void testSystemFontsWithVariationSequenceCmap() {
    using namespace cyvitryx;
    const char* fonts[] = {"C:/Windows/Fonts/seguiemj.ttf", "C:/Windows/Fonts/msgothic.ttc",
                           "C:/Windows/Fonts/YuGothR.ttc", "C:/Windows/Fonts/phagspa.ttf"};
    for (const char* path : fonts) {
        if (!std::filesystem::exists(path)) {
            continue;
        }
        FontAtlas atlas;
        FontAtlasConfig cfg{};
        cfg.pixelHeight = 24.0f;
        cfg.atlasWidth = 512;
        cfg.atlasHeight = 512;
        cfg.mode = AtlasMode::Sdf;
        cfg.firstCodepoint = '0';
        cfg.lastCodepoint = '9';
        const Status st = atlas.loadFromFile(path, cfg); // collections: font index 0
        if (st.failed()) {
            std::fprintf(stderr, "  font rejected: %s\n", path);
        }
        CHECK(st.ok());
    }
}

// Review 2026-12 (finding 2): widened f32 values print their shortest f32 digits, not f64 noise.
void testBindingNumberFormattingShortest() {
    using namespace cyvitryx;
    CHECK(bindingValueToString(BindingValue{static_cast<f64>(0.82f)}) == "0.82"); // was "0.819999992847443"
    CHECK(bindingValueToString(BindingValue{Vec2{0.1f, -0.3f}}) == "(0.1, -0.3)"); // was "(0.100000001490116, ...)"
    CHECK(bindingValueToString(BindingValue{0.1}) == "0.1");
    CHECK(bindingValueToString(BindingValue{1.0 / 3.0}) == "0.3333333333333333"); // full f64 round-trip
    CHECK(bindingValueToString(BindingValue{100000.0}) == "100000");
    CHECK(bindingValueToString(BindingValue{16777217.0}) == "16777217"); // not an exact f32
    CHECK(bindingValueToString(BindingValue{123456789012.0}) == "123456789012");
    CHECK(bindingValueToString(BindingValue{1e-7}) == "1e-07");
    CHECK(bindingValueToString(BindingValue{1e20}) == "1e+20");
    CHECK(bindingValueToString(BindingValue{-2.5}) == "-2.5");
    CHECK(bindingValueToString(BindingValue{0.0}) == "0");

    WidgetTree tree;
    DataContext vm;
    const WidgetId label = widgets::createText(tree, tree.root(), "", 16.0f, "Ratio");
    vm.bind({label, "slider", WidgetBindTarget::Text, "{}", ""});
    vm.setFloat("slider", static_cast<f64>(0.7f));
    CHECK(vm.applyBindings(tree) == 1);
    CHECK(tree.get(label)->payload.text == "0.7");
}

// Review 2026-12 (findings 4, 5, 8).
void testHotReloadRichTextEffectsAndAtlasFull() {
    using namespace cyvitryx;
    // A failing hot reload (document too deep) leaves the current children in place.
    WidgetTree tree;
    EditorApi editor;
    const WidgetId host = widgets::createPanel(tree, tree.root(), "Host");
    const WidgetId existing = widgets::createPanel(tree, host, "Existing");
    CHECK(tree.setIdKey(existing, "keep").ok());
    const usize before = tree.widgetCount();
    CHECK(editor.hotReload(tree, host, makeChainDocument(kUiDocMaxDepth + 1)).failed());
    CHECK(tree.isAlive(existing));
    CHECK(tree.get(host)->children.size() == 1);
    CHECK(tree.widgetCount() == before);
    CHECK(tree.findByIdKey("keep") == existing);
    // A valid reload still replaces them.
    auto reloaded = editor.hotReload(tree, host, makeChainDocument(3), existing);
    CHECK(reloaded.ok());
    CHECK(!tree.isAlive(existing));
    if (reloaded.ok()) {
        CHECK(tree.get(host)->children.size() == 1 && tree.get(host)->children[0] == reloaded.value().rebuiltRoot);
        CHECK(!reloaded.value().restoredSelection.isValid());
    }

    // A closing effect tag closes the topmost open entry of its kind, not a later re-opening.
    const RichTextDocument fx = parseRichText("[wave][shake]a[/wave][wave]b[/wave]c[/shake]d");
    CHECK(fx.runs.size() == 4);
    if (fx.runs.size() == 4) {
        CHECK(fx.runs[0].text == "a" && fx.runs[0].effect == RichTextEffect::Shake);
        CHECK(fx.runs[1].text == "b" && fx.runs[1].effect == RichTextEffect::Wave); // was Shake
        CHECK(fx.runs[2].text == "c" && fx.runs[2].effect == RichTextEffect::Shake);
        CHECK(fx.runs[3].text == "d" && fx.runs[3].effect == RichTextEffect::None);
    }
    const RichTextDocument fx2 = parseRichText("[pulse]x[wave]y[/pulse]z[/wave]w[/wave][/pulse]v");
    CHECK(fx2.runs.size() == 5);
    if (fx2.runs.size() == 5) {
        CHECK(fx2.runs[0].effect == RichTextEffect::Pulse);
        CHECK(fx2.runs[1].effect == RichTextEffect::Wave);
        CHECK(fx2.runs[2].effect == RichTextEffect::Wave);
        CHECK(fx2.runs[3].effect == RichTextEffect::None); // stray closings ignored
        CHECK(fx2.runs[4].effect == RichTextEffect::None);
    }

    // Atlas full: dropped glyphs keep their tile metrics (computed from the bitmap box, no SDF generated).
    const char* winFont = "C:/Windows/Fonts/arial.ttf";
    if (std::filesystem::exists(winFont)) {
        FontAtlas atlas;
        FontAtlasConfig cfg{};
        cfg.pixelHeight = 32.0f;
        cfg.atlasWidth = 48;
        cfg.atlasHeight = 48;
        cfg.mode = AtlasMode::Sdf;
        CHECK(atlas.loadFromFile(winFont, cfg).failed());
        FontAtlas roomy;
        cfg.atlasWidth = 1024;
        cfg.atlasHeight = 1024;
        CHECK(roomy.loadFromFile(winFont, cfg).ok());
        u32 dropped = 0;
        for (u32 cp = 33; cp <= 126; ++cp) {
            const GlyphMetrics* g = atlas.findGlyph(cp);
            const GlyphMetrics* ref = roomy.findGlyph(cp);
            CHECK(g != nullptr && ref != nullptr);
            if (g == nullptr || ref == nullptr) continue;
            if (g->atlasW == 0 && g->size.x > 0.0f) { // packed out (glyphs larger than the atlas keep no tile)
                ++dropped;
                // Same quad as a successfully packed glyph: layout is unaffected by the atlas being full.
                CHECK(g->size.x == ref->size.x && g->size.y == ref->size.y);
                CHECK(g->bearing.x == ref->bearing.x && g->bearing.y == ref->bearing.y);
            }
        }
        CHECK(dropped > 0);
    }
}

} // namespace

int main() {
    testFontAtlasSdfAndMsdf();
    testRichTextAndWordWrap();
    testLocalizationLiveSwitch();
    testMvvmDataBinding();
    testDocumentRoundTripJsonAndBinary();
    testTemplatesAndEditorApi();
    // Audit 2026-12, section 1 regressions + .cyui codec fuzzing
    testJsonDepthLimitAndMalformedInput();
    testBinaryCountAndDepthValidation();
    testCodecFuzzMutations();
    testTransformRoundTripAndSchemaVersions();
    testJsonEscapesAndLocaleIndependentFloats();
    testJsonIntegerAndEnumRanges();
    testObservableReentrancy();
    testDataBindingIndexDedupeAndPurge();
    testStrictUtf8Decoding();
    testFontValidationAndAtlasLimits();
    testLocalizationAndRichTextHostileInput();
    testEditorApiAndTemplateFixes();
    // Review 2026-12 regressions
    testSystemFontsWithVariationSequenceCmap();
    testBindingNumberFormattingShortest();
    testHotReloadRichTextEffectsAndAtlasFull();
    if (gFailures != 0) {
        std::fprintf(stderr, "CyVitryx TextAndDocumentRegression FAILED (%d failures)\n", gFailures);
        return EXIT_FAILURE;
    }
    std::printf("CyVitryx TextAndDocumentRegression PASSED (all Jalon 2 checks OK)\n");
    return EXIT_SUCCESS;
}
