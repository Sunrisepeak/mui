// mstudio.editors: the editors' words in the person's language (editors.cppm's `words`, `spoken`) — a catalog in
// English, the source every key has, and one in Simplified Chinese (messages@1, mlibs.i18n's MessageFormat 2), given
// to omui's languages once.
module mstudio.editors;

import std;
import mlibs.i18n;
import omui.view;

namespace mstudio::editors {

namespace {

constexpr std::string_view words_en = R"words({"$format": "messages@1", "messages": {"studio": {"outline": {"label": "the outline", "none": "Nothing here is designed: an outline lists a domain that has the facet `structure`.", "error": "The outline could not be read.", "empty": "`{$domain}` has no nodes under `{$at}`."}, "preview": {"boxes": "the boxes of {$of}", "picture": "the picture of {$of}"}, "properties": {"label": "the properties", "none": "Nothing here is designed: properties come from a domain with the facet `properties`.", "empty": "Select a node (in the outline, or a pixel of the preview): its properties show here.", "error": "The properties could not be read.", "no_properties": "`{$at}` has no properties."}, "curves": {"none": "Nothing here is designed: easings come from a domain with the facet `properties`.", "empty": "Select a node (in the outline, or a pixel of the preview): its easings show here as curves.", "no_easing": "`{$at}` has no easing: a step's, a transition's or a blend's `ease` shows here.", "label": "the easings of {$at}"}, "keys": {"none": "Nothing here is designed: keys come from a domain with the facet `properties`.", "empty": "Select nodes (in the outline, the timeline or the preview): their keyed properties show here, a row each.", "no_keys_of": "`{$at}` has no keyed property: a clip's keyed properties show here.", "no_keys": "None of the selected nodes has a keyed property.", "nodes": "{$count} nodes", "label": "the keys of {$what}"}, "timeline": {"label": "the timeline", "none": "Nothing here is designed: a timeline reads a domain with the facet `time`.", "error": "The time could not be read.", "moment": "the moment of {$of}", "span": "{$address}, from {$start} s to {$end} s", "empty": "`{$of}` has no timed parts."}, "operations": {"label": "the operations", "parameter": "{$parameter} of {$operation}", "run": "Run", "none": "No domain here has operations."}, "source": {"label": "the source", "none": "Nothing here keeps sources: a source view reads a domain with the facet `sources`.", "named": "the source {$name}"}, "canvas": {"move": "move {$card}", "expand": "Expand", "self": "A card does not hold the canvas: expand it into an area.", "card": "the card {$card}", "ground": "the canvas's ground: drag to look elsewhere", "farther": "Zoom out", "nearer": "Zoom in", "label": "the canvas", "none": "No card is on the canvas: workbench.canvas.place puts an editor here, workbench.canvas.collapse an area."}, "window": {"stop": "Stop agents", "empty": "The layout has no window: workbench.area.open opens an editor in one."}, "assets": {"label": "the assets", "search": "Search the assets", "placeholder": "an id, a kind, a licence…", "none": "This project has no assets: asset.import brings an image or a font in with its licence.", "line": ".input {$used :number}\n.match $used\none {{{$kind} · {$license} · used in {$used} place}}\n* {{{$kind} · {$license} · used in {$used} places}}", "unmatched": "No asset matches “{$query}”."}, "common": {"review": "Mark reviewed"}, "history": {"label": "the history", "undo": "Undo my last change", "mark": "Mark this state", "since": ".input {$count :number}\n.match $count\none {{Since the mark: {$count} difference}}\n* {{Since the mark: {$count} differences}}", "empty": "Nothing has changed yet.", "batch": "{$by} · fact {$fact}", "undone": "{$by} · fact {$fact} · taken back"}, "participants": {"label": "the participants", "stop": "Stop all agents", "none": "This workbench governs no agents.", "counts": "{$selected} selected · {$held} held · {$waiting} waiting", "level": "the level of {$actor}"}, "approvals": {"asks": "{$by} asks: {$operation} ({$effect})", "once": "Allow once", "always": "Always", "refuse": "Refuse"}, "activity": {"label": "the activity", "empty": "Nothing is on record yet."}, "console": {"label": "the console", "line": "a request, as an agent sends it", "log": "Log", "subject": "the subject the log shows (empty: all)", "every": "every subject", "failed": "failures alone", "empty": "Nothing on record here yet.", "trace": "Trace", "stop": "Stop tracing", "stat": "{$name} · {$count} × · {$total} ms in all · {$most} ms at most"}}}})words";
constexpr std::string_view words_zh_hans = R"words({"$format": "messages@1", "messages": {"studio": {"outline": {"label": "大纲", "none": "这里没有可设计的领域：大纲列出具有 `structure` 侧面的领域。", "error": "无法读取大纲。", "empty": "`{$domain}` 在 `{$at}` 之下没有节点。"}, "preview": {"boxes": "{$of} 的框", "picture": "{$of} 的画面"}, "properties": {"label": "属性", "none": "这里没有可设计的领域：属性来自具有 `properties` 侧面的领域。", "empty": "选择一个节点（在大纲中，或预览中的一个像素）：它的属性显示在这里。", "error": "无法读取属性。", "no_properties": "`{$at}` 没有属性。"}, "curves": {"none": "这里没有可设计的领域：缓动来自具有 `properties` 侧面的领域。", "empty": "选择一个节点（在大纲中，或预览中的一个像素）：它的缓动以曲线显示在这里。", "no_easing": "`{$at}` 没有缓动：步骤、过渡或混合的 `ease` 显示在这里。", "label": "{$at} 的缓动"}, "keys": {"none": "这里没有可设计的领域：关键帧来自具有 `properties` 侧面的领域。", "empty": "选择节点（在大纲、时间线或预览中）：它们带关键帧的属性显示在这里，每个一行。", "no_keys_of": "`{$at}` 没有带关键帧的属性：片段带关键帧的属性显示在这里。", "no_keys": "所选节点都没有带关键帧的属性。", "nodes": "{$count} 个节点", "label": "{$what} 的关键帧"}, "timeline": {"label": "时间线", "none": "这里没有可设计的领域：时间线读取具有 `time` 侧面的领域。", "error": "无法读取时间。", "moment": "{$of} 的时刻", "span": "{$address}，从 {$start} 秒到 {$end} 秒", "empty": "`{$of}` 没有带时间的部分。"}, "operations": {"label": "操作", "parameter": "{$operation} 的 {$parameter}", "run": "运行", "none": "这里没有领域提供操作。"}, "source": {"label": "源", "none": "这里没有保存源的领域：源视图读取具有 `sources` 侧面的领域。", "named": "源 {$name}"}, "canvas": {"move": "移动 {$card}", "expand": "展开", "self": "卡片中不能放画布：请把它展开为一个区域。", "card": "卡片 {$card}", "ground": "画布的底面：拖动以查看别处", "farther": "缩小", "nearer": "放大", "label": "画布", "none": "画布上没有卡片：workbench.canvas.place 把编辑器放到这里，workbench.canvas.collapse 收起一个区域。"}, "window": {"stop": "停止 Agent", "empty": "布局中没有窗口：workbench.area.open 在其中打开一个编辑器。"}, "assets": {"label": "资产", "search": "搜索资产", "placeholder": "标识、种类、许可证……", "none": "这个项目没有资产：asset.import 连同许可证导入图片或字体。", "line": "{$kind} · {$license} · 用于 {$used} 处", "unmatched": "没有资产匹配“{$query}”。"}, "common": {"review": "标记为已审阅"}, "history": {"label": "历史", "undo": "撤销我的上一次更改", "mark": "标记此状态", "since": "自标记以来：{$count} 处不同", "empty": "还没有任何更改。", "batch": "{$by} · 事实 {$fact}", "undone": "{$by} · 事实 {$fact} · 已撤回"}, "participants": {"label": "参与者", "stop": "停止所有 Agent", "none": "这个工作台不管理任何 Agent。", "counts": "已选 {$selected} · 持有 {$held} · 等待 {$waiting}", "level": "{$actor} 的等级"}, "approvals": {"asks": "{$by} 请求：{$operation}（{$effect}）", "once": "允许一次", "always": "总是允许", "refuse": "拒绝"}, "activity": {"label": "活动", "empty": "还没有记录。"}, "console": {"label": "控制台", "line": "一个请求，与 Agent 发送的相同", "log": "日志", "subject": "日志显示的主体（空：全部）", "every": "所有主体", "failed": "只看失败", "empty": "这里还没有记录。", "trace": "追踪", "stop": "停止追踪", "stat": "{$name} · {$count} 次 · 共 {$total} 毫秒 · 最长 {$most} 毫秒"}}}})words";

}  // namespace

void load_words() {
    static const bool loaded = [] {
        omui::Languages& languages = omui::languages();
        for (const auto& [tag, json] : {std::pair{"en", words_en}, {"zh-Hans", words_zh_hans}})
            if (const auto locale = mlibs::i18n::Locale::parse(tag))
                if (auto read = languages.add_messages(*locale, json, std::format("mstudio.editors.{}.messages.xdef.json", tag)); !read)
                    for (const auto& problem : read.error()) std::println(std::cerr, "mstudio.editors: {}", problem.text());
        return true;
    }();
    (void)loaded;
}

std::string words(std::string_view key, const omui::Value& args) {
    load_words();
    return omui::translate(std::format("studio.{}", key), args);
}

omui::Source spoken(std::string key, std::vector<omui::TrArg> args) {
    load_words();
    return omui::tr("studio." + key, std::move(args));
}

}  // namespace mstudio::editors
