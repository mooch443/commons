#include <commons.pc.h>
#include <file/DataLocation.h>
#include <gui/DynamicGUI.h>
#include <gui/GUITaskQueue.h>
#include <gui/IMGUIBase.h>
#include <gui/LabeledField.h>
#include <gui/ParseLayoutTypes.h>
#include <gui/dyn/Action.h>
#include <gui/dyn/ParseText.h>
#include <gui/types/Combobox.h>
#include <misc/CommandLine.h>
#include <misc/DisplayValue.h>
#include <misc/GlobalSettings.h>
#include <misc/default_settings.h>

using namespace cmn;
using namespace cmn::gui;
using namespace cmn::gui::dyn;

namespace {

constexpr auto layout_file = "/layout-preview.jsonc";
constexpr auto pending_file = "/layout-preview.pending";
constexpr auto sample_image = "/layout-preview-image.png";
constexpr auto sample_video = "/layout-preview-video.png";
constexpr auto parameter_picker = "preview-parameter-picker";
constexpr auto image_module = "preview-sample-image";

class PreviewVideo final : public Entangled {
    ExternalImage _image;
    Timer _clock;
    size_t _frame{0};
    double _frame_seconds{0.1};

    static const std::vector<Image::Ptr>& frames() {
        static const auto decoded = [] {
            auto sheet = cv::imread(sample_video, cv::IMREAD_COLOR);
            // The sheet contains consecutive 16:9 frames in one row.
            const auto width = sheet.rows * 16 / 9;
            if(sheet.empty() || width == 0 || sheet.cols % width != 0)
                throw InvalidArgumentException("Could not load the bundled preview animation.");

            cv::cvtColor(sheet, sheet, cv::COLOR_BGR2RGBA);
            std::vector<Image::Ptr> frames;
            for(int x = 0; x < sheet.cols; x += width)
                frames.emplace_back(Image::Make(sheet(cv::Rect(x, 0, width, sheet.rows)).clone()));
            return frames;
        }();
        return decoded;
    }

public:
    PreviewVideo(double frame_seconds, double alpha) {
        const auto& first = *frames().front();
        _image.set_source(Image::Make(first));
        set_size(Size2(640, 360));
        set_frame_seconds(frame_seconds);
        set_opacity(alpha);
        set_animating(true);
    }

    void set_frame_seconds(double seconds) {
        if(std::isfinite(seconds) && seconds > 0)
            _frame_seconds = std::max(seconds, 1.0 / 120.0);
    }

    void set_opacity(double alpha) {
        if(std::isfinite(alpha))
            _image.set_color(White.multiply_alpha(static_cast<float>(std::clamp(alpha, 0.0, 1.0))));
    }

    void update() override {
        const auto& sequence = frames();
        const auto frame = static_cast<size_t>(std::floor(std::fmod(
            std::max(0.0, _clock.elapsed()) / _frame_seconds, static_cast<double>(sequence.size()))));
        if(_frame != frame) {
            _image.update_with(*sequence.at(frame));
            _frame = frame;
        }
        _image.set_scale(Vec2(width() / _image.width(), height() / _image.height()));
        OpenContext([this] { advance_wrap(_image); });
    }
};

struct Document {
    uint32_t revision;
    std::string text;
};

struct Diagnostic {
    std::string kind;
    std::string detail;

    auto operator<=>(const Diagnostic&) const = default;
};

struct PreviewLayout {
    std::set<std::string> names;
    std::set<std::string> locals;
    std::set<std::string> settings;
    std::map<std::string, bool> missing_variables;
    std::vector<std::string> skipped_actions;
    std::set<Diagnostic> diagnostics;

    void collect_names(const glz::generic&);
    void prepare(glz::generic&, bool controls);
    void prepare_string(std::string_view field, glz::generic&);
};

void PreviewLayout::collect_names(const glz::generic& node) {
    if(node.is_array()) {
        for(const auto& item : node.get_array())
            collect_names(item);
    } else if(node.is_object()) {
        for(const auto& [key, value] : node.get_object()) {
            if(is_in(key, "name", "as") && value.is_string())
                names.insert(value.get<std::string>());
            collect_names(value);
        }
    }
}

void PreviewLayout::prepare_string(std::string_view field, glz::generic& value) {
    auto text = value.get<std::string>();
    const bool action = is_in(field, "action", "on_text_changed", "hover", "unhover",
                              "drag", "click", "deselect", "add_action", "remove_action");
    if(action && not text.empty()) {
        const auto parsed = PreAction::fromStr(text);
        if(parsed.name == "set" && parsed.parameters.size() == 2
           && not parsed.parameters.front().empty() && parsed.parameters.front().find('{') == std::string_view::npos)
        {
            settings.emplace(parsed.parameters.front());
        }
        if(parsed.name != "set" && parsed.name != "set-local") {
            const auto index = skipped_actions.size();
            skipped_actions.push_back(std::move(text));
            value = "preview-ignored-action:" + std::to_string(index);
            return;
        }
    }

    if(text.find('{') == std::string::npos)
        return;

    auto parsed = pattern::UnresolvedStringPattern::prepare(text);
    for(const auto* expression : parsed.all_patterns) {
        const auto& props = expression->resolved;
        if(props.name == "global" && not props.subs.empty() && not props.subs.front().empty())
            settings.insert(props.subs.front());

        if(not props.name.empty() && not names.contains(props.name)) {
            missing_variables.try_emplace(props.name, false);
            if(not props.optional)
                diagnostics.emplace("unresolved variable", props.name);
        }
    }

    if(not is_in(field, "text", "detail", "tooltip", "placeholder"))
        return;

    std::vector<std::tuple<size_t, size_t, std::string>> replacements;
    const auto parts = pattern::parse_words<false>(text);
    for(const auto& part : parts) {
        const auto* expression = std::get_if<pattern::Unprepared>(&part);
        if(not expression || expression->optional || not expression->parameters.empty())
            continue;

        const auto props = extractControls(expression->original);
        if(not missing_variables.contains(std::string(props.name)))
            continue;

        const auto offset = static_cast<size_t>(expression->original.data() - text.data());
        if(offset > 0 && text[offset - 1] == '{' && offset + expression->original.size() < text.size()
           && text[offset + expression->original.size()] == '}')
        {
            replacements.emplace_back(offset - 1, expression->original.size() + 2,
                                      "[" + std::string(expression->original) + "]");
        }
    }
    for(auto it = replacements.rbegin(); it != replacements.rend(); ++it) {
        const auto& [offset, length, label] = *it;
        text.replace(offset, length, label);
    }
    value = std::move(text);
}

void PreviewLayout::prepare(glz::generic& node, bool controls) {
    if(node.is_array()) {
        for(auto& child : node.get_array())
            prepare(child, controls);
        return;
    }
    if(not node.is_object())
        return;

    auto& object = node.get_object();
    if(const auto control = object.find("type");
       controls && control != object.end() && control->second.is_string())
    {
        auto type = control->second.get<std::string>();
        const auto has_choices = [&](std::string_view key) {
            const auto entry = object.find(key);
            return entry != object.end() && (not entry->second.is_array() || not entry->second.get_array().empty());
        };
        if(type == "combobox" && not has_choices("items") && not has_choices("options")
           && (not object.contains("var") || (object.at("var").is_string() && object.at("var").get<std::string>().empty())))
        {
            type = "settings";
            control->second = type;
            object["var"] = std::string{};
        }
        const auto var = object.find("var");
        const auto add_module = [&](const char* name) {
            auto& modules = object["modules"];
            if(not modules.is_array())
                modules = glz::generic::array_t{};
            modules.get_array().emplace_back(std::string(name));
        };
        std::string placeholder;
        if(type == "image") {
            const auto path = object.find("path");
            if(path != object.end() && path->second.is_string()) {
                const auto label = path->second.get<std::string>();
                if(not label.empty() && label != sample_image)
                    diagnostics.emplace("using sample image", label);
            }
            object.erase("path");
            add_module(image_module);
        } else if(is_in(type, "video", "processed_video", "preprocessed_video")) {
            control->second = std::string("video");
            object.erase("path");
        } else if(type == "settings") {
            const auto name = var != object.end() && var->second.is_string()
                ? var->second.get<std::string>() : std::string{};
            if(name.empty() && var != object.end() && var->second.is_string()) {
                add_module(parameter_picker);
            } else if(name.empty()) {
                placeholder = "[Setting]";
            } else if(Context::is_local_setting_name(name) && not locals.contains(name)) {
                placeholder = "[Setting: " + name + "]";
            } else if(not locals.contains(name)) {
                const bool dynamic = name.find('{') != std::string::npos;
                if(not dynamic)
                    settings.insert(name);

                for(auto& [key, value] : object)
                    if(value.is_string())
                        prepare_string(key, value);

                auto fallback = object;
                fallback["type"] = std::string("stext");
                fallback["text"] = dynamic ? "[Setting: " + name + "]" : settings::htmlify("[Setting: " + name + "]");
                node = glz::generic::object_t{
                    {"type", std::string("condition")},
                    {"var", "{preview_setting_available:" + name + "}"},
                    {"then", std::move(object)},
                    {"else", std::move(fallback)}
                };
                return;
            }
        } else if(not LayoutType::has(type) || is_in(type, "unknown", "combobox")) {
            diagnostics.emplace("unsupported control", type);
            placeholder = "[" + type + "]";
        }

        if(not placeholder.empty()) {
            // Keep the original bounds and styling on controls that need application data.
            object["type"] = std::string("stext");
            object["text"] = settings::htmlify(placeholder);
            return;
        }

        if(var != object.end() && var->second.is_string() && is_in(type, "each", "list", "condition")) {
            auto spec = var->second.get<std::string>();
            const auto token = utils::trim(std::string_view(spec));
            if(not token.empty() && std::isalpha(static_cast<unsigned char>(token.front()))
               && std::ranges::all_of(token, [](unsigned char ch) {
                   return std::isalnum(ch) || ch == '_' || ch == '.';
               }))
            {
                const auto props = extractControls(token);
                if(type == "condition" && token != "true" && token != "false" && token != "null") {
                    var->second = "{" + std::string(token) + "}";
                } else if(type != "condition" && not names.contains(std::string(props.name))) {
                    missing_variables[std::string(props.name)] = true;
                    diagnostics.emplace("unavailable collection", std::string(token));
                }
            } else if(type != "condition" && not token.empty() && token.front() == '{' && token.back() == '}') {
                const auto parsed = pattern::UnresolvedStringPattern::prepare(token);
                if(parsed.all_patterns.size() == 1) {
                    const auto& props = parsed.all_patterns.front()->resolved;
                    if(props.parameters.empty() && not names.contains(props.name))
                        missing_variables[props.name] = true;
                }
            }
        }
    }

    for(auto& [key, value] : object) {
        if(value.is_string())
            prepare_string(key, value);
        else
            prepare(value, controls && is_in(key, "children", "then", "else", "do"));
    }
}

struct Preview {
    using SettingEdit = std::tuple<std::string, std::string, std::optional<std::string>, bool, std::vector<std::string>>;
    using SettingsSnapshot = std::map<std::string, std::map<std::string, std::string>>;
    using SettingValue = std::variant<std::string, bool, double, Vec2, std::vector<std::string>, std::vector<double>>;

    struct SettingType {
        std::string kind{"string"};
        bool optional{false};
        std::vector<std::string> choices;
        std::optional<std::string> last_choice;
        bool operator==(const SettingType&) const = default;
    };

    struct SettingDefault {
        SettingType type;
        std::optional<std::string> text;
        bool operator==(const SettingDefault&) const = default;
    };

    std::optional<Document> pending;
    std::vector<std::string> pending_settings;
    std::optional<uint32_t> revision;
    Vec2 window_size{1, 1};
    bool has_layout{false};
    bool showing_last_layout{false};
    bool diagnostics_changed{false};
    bool settings_added{false};
    std::set<Diagnostic> diagnostics;
    std::map<std::string, bool> mock_variables;
    std::set<std::string> sample_names;
    std::string sample_json;
    std::vector<std::string> skipped_actions;
    std::set<std::string> setting_names;
    std::set<std::string> preview_keys;
    std::map<std::string, SettingType> setting_types;
    std::map<std::string, SettingDefault> setting_defaults;
    std::set<std::string> temporary_overrides;
    std::optional<SettingsSnapshot> published_settings;
    std::vector<Dropdown::TextItem> parameter_items;
    GUITaskQueue_t queue;
    DynamicGUI layout;

    void report(std::string_view kind, std::string_view detail) {
        diagnostics_changed |= diagnostics.emplace(std::string(kind), std::string(detail)).second;
    }

    std::expected<void, std::string> apply(const std::string& text);
    bool ensure_setting(const std::string& name);
    static SettingValue parse_setting(const std::string& name, const SettingType& type,
                                      const std::optional<std::string>& text);
    void write_setting(const std::string& name, SettingType type, const std::optional<std::string>& text);
    void set_setting(const std::string& name, SettingType type, const std::optional<std::string>& text);
    void validate_enum_settings();
    void publish_settings();
    void update_parameter_picker(HashedObject&) const;
    void update(DrawStructure& graph, IMGUIBase* window);
};

Preview preview;

EM_JS(void, send_preview_diagnostics, (uint32_t revision, bool showing_last_layout, const char* json), {
    Module.previewDiagnostics(revision, Boolean(showing_last_layout), JSON.parse(UTF8ToString(json)));
});

EM_JS(void, send_preview_settings, (const char* json), {
    Module.previewSettings(JSON.parse(UTF8ToString(json)));
});

const glz::generic& sample_variable(const glz::generic& sample, const VarProps& props) {
    static const glz::generic missing;
    auto* value = &sample;
    for(const auto& name : props.subs) {
        if(value->is_object() && value->contains(name)) {
            value = &value->at(name);
        } else if(value->is_array()) {
            uint16_t index{};
            const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), index);
            if(error != std::errc{} || end != name.data() + name.size() || index >= value->get_array().size())
                return missing;
            value = &value->get_array()[index];
        } else {
            return missing;
        }
    }
    return sample;
}

std::expected<void, std::string> Preview::apply(const std::string& text) {
    try {
        glz::generic document;
        if(auto error = glz::read_jsonc(document, text);
           error != glz::error_code::none)
        {
            return std::unexpected(glz::format_error(error, text));
        }
        if(not document.is_object() || not document.contains("objects") || not document.at("objects").is_array())
            return std::unexpected("A layout must contain an 'objects' array.");

        std::map<std::string, SettingDefault> declared_settings;
        if(document.contains("preview_settings")) {
            const auto& section = document.at("preview_settings");
            if(not section.is_object())
                return std::unexpected("'preview_settings' must be an object.");

            for(const auto& [name, entry] : section.get_object()) {
                if(name.empty() || (not preview_keys.contains(name) && GlobalSettings::has_value(name)))
                    throw InvalidArgumentException("Invalid preview setting name ", name, ".");
                if(not entry.is_object() || not entry.contains("default"))
                    throw InvalidArgumentException("Preview setting ", name, " needs a 'default' value.");
                if(entry.contains("type") && not entry.at("type").is_string())
                    throw InvalidArgumentException("'type' must be a string for preview setting ", name, ".");
                if(entry.contains("optional") && not entry.at("optional").is_boolean())
                    throw InvalidArgumentException("'optional' must be a boolean for preview setting ", name, ".");

                SettingDefault definition;
                auto& type = definition.type;
                if(entry.contains("type"))
                    type.kind = entry.at("type").get<std::string>();
                if(entry.contains("optional"))
                    type.optional = entry.at("optional").get<bool>();
                if(entry.contains("choices")) {
                    if(type.kind != "enum" || glz::read_json(type.choices, entry.at("choices")))
                        throw InvalidArgumentException("'choices' must be an array of strings for enum setting ", name, ".");
                }

                const auto& value = entry.at("default");
                if(not value.is_null()) {
                    if(type.kind == "string" || type.kind == "enum") {
                        if(not value.is_string())
                            throw InvalidArgumentException("Use a JSON string as the default for ", name, ".");
                        definition.text = value.get<std::string>();
                    } else {
                        auto encoded = glz::write_json(value);
                        if(not encoded)
                            throw InvalidArgumentException("Could not read the default for ", name, ".");
                        definition.text = std::move(*encoded);
                    }
                }

                parse_setting(name, type, definition.text);
                declared_settings.emplace(name, std::move(definition));
            }
            document.get_object().erase("preview_settings");
        }

        PreviewLayout prepared;
        prepared.names = {"if", "for", "i", "idx", "index", "pindex", "tag", "text",
                          "hovered", "selected", "width_of", "height_of", "pos", "dimensions", "mouse_relative"};
        for(const auto& [name, _] : layout.context.system_variables())
            prepared.names.insert(name);
        for(const auto& [name, _] : layout.context.variables)
            if(not mock_variables.contains(name) && not sample_names.contains(name))
                prepared.names.insert(name);
        if(document.contains("defaults") && document.at("defaults").is_object()) {
            const auto& defaults = document.at("defaults");
            if(defaults.contains("vars") && defaults.at("vars").is_object())
                for(const auto& [name, _] : defaults.at("vars").get_object())
                    prepared.names.insert(name);
        }
        if(document.contains("locals") && document.at("locals").is_object()) {
            for(const auto& [name, _] : document.at("locals").get_object())
                prepared.locals.insert("local." + name);
        }

        glz::generic::object_t samples;
        if(document.contains("preview_variables")) {
            auto& section = document.at("preview_variables");
            if(not section.is_object())
                return std::unexpected("'preview_variables' must be an object.");
            samples = std::move(section.get_object());
            document.get_object().erase("preview_variables");
            for(const auto& [name, _] : samples) {
                if(name.empty() || not prepared.names.insert(name).second)
                    throw InvalidArgumentException("Invalid or reserved preview variable name ", name, ".");
            }
        }
        auto encoded_samples = glz::write_json(samples);
        if(not encoded_samples)
            return std::unexpected("Could not read the preview variables.");

        prepared.collect_names(document.at("objects"));
        prepared.prepare(document.at("objects"), true);
        if(document.contains("defaults") && document.at("defaults").is_object()) {
            auto& defaults = document.at("defaults");
            if(defaults.contains("vars") && defaults.at("vars").is_object())
                for(auto& [_, value] : defaults.at("vars").get_object())
                    if(value.is_string())
                        prepared.prepare_string({}, value);
        }

        auto normalized = glz::write_json(document);
        if(not normalized)
            return std::unexpected("Could not prepare the layout for preview.");
        // Validate declarations before publishing a new file to DynamicGUI's normal loader.
        if(auto parsed = dyn::load(*normalized); not parsed)
            return std::unexpected(parsed.error());

        if(layout.read_file_future.valid()) {
            layout.read_file_future.wait();
            layout.read_file_future = {};
            layout.previous.clear();
        }

        std::ofstream output(pending_file, std::ios::binary | std::ios::trunc);
        output << *normalized;
        output.close();
        if(not output || std::rename(pending_file, layout_file) != 0)
            return std::unexpected("Could not update the preview's in-memory layout file.");

        for(const auto& [name, _] : mock_variables)
            layout.context.variables.erase(name);
        for(const auto& name : sample_names)
            layout.context.variables.erase(name);
        sample_names.clear();
        for(auto& [name, sample] : samples) {
            sample_names.insert(name);
            if(sample.is_string()) {
                layout.context.variables.emplace(VarFunc(name, [value = sample.get<std::string>()](const VarProps&) {
                    return value;
                }));
            } else {
                layout.context.variables.emplace(VarFunc(name, [sample = std::move(sample)](const VarProps& props) -> const glz::generic& {
                    return sample_variable(sample, props);
                }));
            }
        }
        if(sample_json != *encoded_samples) {
            sample_json = std::move(*encoded_samples);
            layout.previous.clear();
        }

        for(const auto& [name, collection] : prepared.missing_variables) {
            if(collection)
                layout.context.variables.emplace(VarFunc(name, [](const VarProps&) { return std::vector<std::string>{}; }));
            else
                layout.context.variables.emplace(VarFunc(name, [](const VarProps&) { return std::string("null"); }));
        }
        mock_variables = std::move(prepared.missing_variables);
        skipped_actions = std::move(prepared.skipped_actions);
        setting_names = std::move(prepared.settings);
        for(const auto& [name, _] : declared_settings)
            setting_names.insert(name);
        if(declared_settings != setting_defaults) {
            for(const auto& [name, _] : setting_defaults) {
                if(not declared_settings.contains(name) && not temporary_overrides.contains(name))
                    write_setting(name, {}, std::string{});
            }
            for(const auto& [name, definition] : declared_settings) {
                if(temporary_overrides.contains(name))
                    continue;
                auto old = setting_defaults.find(name);
                if(old == setting_defaults.end() || old->second != definition)
                    write_setting(name, definition.type, definition.text);
            }
            setting_defaults = std::move(declared_settings);
            layout.previous.clear();
        }
        for(const auto& name : setting_names)
            ensure_setting(name);
        diagnostics.merge(prepared.diagnostics);
        layout.path = file::Path(layout_file);
        layout.first_load = true;
        return {};
    } catch (const std::exception& e) {
        return std::unexpected(e.what());
    }
}

bool Preview::ensure_setting(const std::string& name) {
    if(name.empty())
        return false;
    if(preview_keys.contains(name))
        return true;
    if(GlobalSettings::has_value(name))
        return false;

    GlobalSettings::write_value<NoType>(name) = std::string{};
    preview_keys.insert(name);
    return true;
}

Preview::SettingValue Preview::parse_setting(const std::string& name, const SettingType& type,
                                             const std::optional<std::string>& text)
{
    if(not text && not type.optional)
        throw InvalidArgumentException("Enable Optional to leave ", name, " unset.");

    SettingValue value = text.value_or("");
    if(type.kind == "bool") {
        bool parsed{};
        if(text && glz::read_json(parsed, *text))
            throw InvalidArgumentException("Use true or false for ", name, ".");
        value = parsed;
    } else if(type.kind == "number") {
        double parsed{};
        if(text && (glz::read_json(parsed, *text) || not std::isfinite(parsed)))
            throw InvalidArgumentException("Use a finite number for ", name, ".");
        value = parsed;
    } else if(type.kind == "vec2") {
        std::vector<Float2_t> parsed;
        if(text && (glz::read_json(parsed, *text) || parsed.size() != 2
                    || not std::ranges::all_of(parsed, [](auto v) { return std::isfinite(v); })))
            throw InvalidArgumentException("Use [x, y] for ", name, ".");
        value = text ? Vec2(parsed[0], parsed[1]) : Vec2{};
    } else if(type.kind == "array") {
        std::vector<std::string> parsed;
        if(text && glz::read_json(parsed, *text))
            throw InvalidArgumentException("Use a JSON array of strings for ", name, ".");
        value = std::move(parsed);
    } else if(type.kind == "number_array") {
        std::vector<double> parsed;
        if(text && (glz::read_json(parsed, *text)
                    || not std::ranges::all_of(parsed, [](double number) { return std::isfinite(number); })))
            throw InvalidArgumentException("Use a JSON array of finite numbers for ", name, ".");
        value = std::move(parsed);
    } else if(type.kind == "enum") {
        if(type.choices.empty() || std::set(type.choices.begin(), type.choices.end()).size() != type.choices.size())
            throw InvalidArgumentException("Enter unique choices for ", name, ".");
        if(text && std::ranges::find(type.choices, *text) == type.choices.end())
            throw InvalidArgumentException("Select one of the enum choices for ", name, ".");
    } else if(type.kind != "string")
        throw InvalidArgumentException("Unknown preview setting type ", type.kind, ".");
    return value;
}

void Preview::write_setting(const std::string& name, SettingType type, const std::optional<std::string>& text) {
    if(name.empty())
        throw InvalidArgumentException("Expected a preview setting name.");
    if(not preview_keys.contains(name) && GlobalSettings::has_value(name))
        throw InvalidArgumentException("Cannot override renderer setting ", name, ".");

    const auto value = parse_setting(name, type, text);
    if(type.kind == "enum")
        type.last_choice = text;

    const auto previous = setting_types.find(name);
    const auto& old = previous == setting_types.end() ? SettingType{} : previous->second;
    const auto storage_type = [](const SettingType& setting) -> std::string_view {
        return setting.kind == "enum" ? std::string_view("string") : setting.kind;
    };
    if(preview_keys.contains(name) && (storage_type(old) != storage_type(type) || old.optional != type.optional)) {
        // Labeled fields bind to a property's type when they are constructed.
        auto context = std::move(layout.context);
        auto path = layout.path;
        layout.clear();
        layout.context = std::move(context);
        layout.path = std::move(path);
        GlobalSettings::write([&](Configuration& config) { config.values.erase(name); });
    }

    std::visit([&](const auto& typed) {
        auto ref = GlobalSettings::write_value<NoType>(name);
        if(type.optional) {
            std::optional<std::decay_t<decltype(typed)>> optional;
            if(text)
                optional = typed;
            ref = optional;
        } else {
            ref = typed;
        }
    }, value);
    settings_added |= preview_keys.insert(name).second;
    setting_types.insert_or_assign(name, std::move(type));
}

void Preview::set_setting(const std::string& name, SettingType type, const std::optional<std::string>& text) {
    if(type.kind.empty()) {
        if(auto it = setting_defaults.find(name); it != setting_defaults.end())
            write_setting(name, it->second.type, it->second.text);
        else
            write_setting(name, {}, std::string{});
        temporary_overrides.erase(name);
    } else {
        write_setting(name, std::move(type), text);
        temporary_overrides.insert(name);
    }
    setting_names.insert(name);
}

void Preview::validate_enum_settings() {
    for(auto& [name, type] : setting_types) {
        if(type.kind != "enum")
            continue;

        const auto value = type.optional
            ? GlobalSettings::read_value<std::optional<std::string>>(name).value_or(std::nullopt)
            : GlobalSettings::read_value<std::string>(name);
        if(not value || std::ranges::find(type.choices, *value) != type.choices.end()) {
            type.last_choice = value;
        } else {
            auto ref = GlobalSettings::write_value<NoType>(name);
            if(type.optional)
                ref = type.last_choice;
            else
                ref = type.last_choice.value_or(type.choices.front());
            report("setting error", "Select one of the enum choices for " + name + ".");
        }
    }
}

void Preview::publish_settings() {
    auto settings = GlobalSettings::read([&](const Configuration& config) {
        SettingsSnapshot snapshot;
        for(const auto& name : setting_names) {
            if(not preview_keys.contains(name))
                continue;
            const auto property = config.values.at(name);
            auto& entry = snapshot[name];
            const auto value = sprite::display_property(property);
            if(auto it = setting_types.find(name);
               it != setting_types.end() && (setting_defaults.contains(name) || temporary_overrides.contains(name)))
            {
                const auto& type = it->second;
                entry["type"] = type.kind;
                if(type.optional)
                    entry["optional"] = "true";
                if(not type.optional || property.get().optional_has_value())
                    entry["value"] = value;
                if(type.kind == "enum") {
                    if(auto choices = glz::write_json(type.choices); choices)
                        entry["choices"] = std::move(*choices);
                }
            } else if(not value.empty()) {
                entry["type"] = "string";
                entry["value"] = value;
            }
        }
        return snapshot;
    });

    if(settings != published_settings) {
        parameter_items.clear();
        parameter_items.reserve(settings.size());
        for(const auto& [name, _] : settings)
            parameter_items.emplace_back(name);
        if(auto json = glz::write_json(settings); json)
            send_preview_settings(json->c_str());
        published_settings = std::move(settings);
    }
}

void Preview::update_parameter_picker(HashedObject& object) const {
    if(auto* field = dynamic_cast<LabeledCombobox*>(object._value_box.get())) {
        const auto& combo = field->_combo;
        if(not combo->parameter().empty() && not setting_names.contains(combo->parameter()))
            combo->set(ParmName{});
        combo->dropdown()->set_items(parameter_items);
    }
}

void Preview::update(DrawStructure& graph, IMGUIBase* window) {
    window_size = Vec2(graph.width(), graph.height());
    if(pending) {
        auto document = std::move(*pending);
        pending.reset();
        revision = document.revision;
        diagnostics.clear();
        diagnostics_changed = true;
        showing_last_layout = false;
        if(auto result = apply(document.text);
           not result)
        {
            report("layout error", result.error());
            showing_last_layout = has_layout;
        } else
            has_layout = true;
    }

    if(not pending_settings.empty()) {
        diagnostics_changed |= std::erase_if(diagnostics, [](const auto& issue) {
            return issue.kind == "setting error";
        }) != 0;
    }

    for(const auto& edit : std::exchange(pending_settings, {})) {
        try {
            SettingEdit fields;
            if(glz::read_json(fields, edit))
                throw InvalidArgumentException("Invalid preview setting edit.");
            auto& [name, type, value, optional, choices] = fields;
            if(setting_names.contains(name))
                set_setting(name, {std::move(type), optional, std::move(choices), {}}, value);
        } catch(const std::exception& e) {
            report("setting error", e.what());
        }
    }

    if(std::exchange(settings_added, false) && has_layout) {
        // Recreate expressions and controls that were evaluated before the setting existed.
        if(layout.read_file_future.valid()) {
            layout.read_file_future.wait();
            layout.read_file_future = {};
        }
        layout.previous.clear();
        layout.first_load = true;
    }

    if(has_layout) {
        try {
            validate_enum_settings();
            layout.update(graph, nullptr);
            queue.processTasks(window, graph);
        } catch (const std::exception& e) {
            report("render error", e.what());
        }
    }

    if(revision && diagnostics_changed) {
        std::vector<std::map<std::string, std::string>> issues;
        issues.reserve(diagnostics.size());
        for(const auto& [kind, detail] : diagnostics)
            issues.push_back({{"kind", kind}, {"detail", detail}});
        auto json = glz::write_json(issues);
        if(json)
            send_preview_diagnostics(*revision, showing_last_layout, json->c_str());
        diagnostics_changed = false;
    }

    if(has_layout)
        publish_settings();
}

}

extern "C" EMSCRIPTEN_KEEPALIVE void preview_set_layout(const char* text, size_t length, uint32_t revision) {
    preview.pending = Document{revision, std::string(text, length)};
}

extern "C" EMSCRIPTEN_KEEPALIVE void preview_set_setting(const char* text, size_t length) {
    preview.pending_settings.emplace_back(text, length);
}

int main(int argc, char** argv) {
    file::DataLocation::create();
    GlobalSettings::create();
    CommandLine::init(argc, argv);
    file::DataLocation::register_path("app", [](const Configuration&, file::Path path) {
        return path.is_absolute() ? path : CommandLine::instance().wd() / path;
    });

    IMGUIBase* window = nullptr;
    preview.layout.gui = &preview.queue;
    preview.layout.context.variables = {
        VarFunc("window_size", [](const VarProps&) { return preview.window_size; }),
        VarFunc("video_size", [](const VarProps&) { return Vec2(1280, 720); }),
        VarFunc("video_length", [](const VarProps&) { return 0; }),
        VarFunc("preview_setting_available", [](const VarProps& props) {
            if(props.parameters.empty() || props.first().empty())
                return false;
            const auto& name = props.first();
            if(Context::is_local_setting_name(name))
                return true;
            if(preview.ensure_setting(name)) {
                preview.setting_names.insert(name);
                return true;
            }
            return false;
        }),
        VarFunc("global", [](const VarProps& props) -> std::string {
            if(not props.subs.empty()) {
                const auto& name = props.subs.front();
                if(auto property = GlobalSettings::read_value<NoType>(name);
                   property.valid())
                {
                    return sprite::display_property(property);
                }
                if(preview.ensure_setting(name))
                    preview.setting_names.insert(name);
            }
            return {};
        })
    };
    preview.layout.context.actions = {
        ActionFunc("set", [](const Action& action) {
            try {
                if(action.parameters.size() != 2)
                    throw InvalidArgumentException("Expected set:<name>:<value>.");
                const auto type = preview.setting_types.find(action.first());
                const auto definition = type == preview.setting_types.end() ? Preview::SettingType{} : type->second;
                const auto value = definition.optional && action.last() == "null"
                    ? std::nullopt : std::optional(action.last());
                preview.set_setting(action.first(), definition, value);
            } catch(const std::exception& e) {
                preview.report("action error", e.what());
            }
        }),
        ActionFunc("preview-ignored-action", [](const Action& action) {
            if(action.parameters.empty())
                return;
            size_t index{};
            const auto& text = action.first();
            if(const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), index);
               error == std::errc{} && end == text.data() + text.size() && index < preview.skipped_actions.size())
            {
                preview.report("skipped action", preview.skipped_actions[index]);
            }
        })
    };
    dyn::Modules::add(Modules::Module{
        ._name = "draggable",
        ._apply = [](size_t, const glz::generic&, const Context&, State&, const Layout::Ptr& object) {
            object->set_draggable();
        }
    });
    dyn::Modules::add(Modules::Module{
        ._name = parameter_picker,
        ._apply = [](size_t hash, const glz::generic&, const Context&, State& state, const Layout::Ptr& object) {
            preview.update_parameter_picker(*state.get_monostate(hash, object));
            // Each picker owns its combobox, including when several are parsed in one frame.
            state._last_settings_box = nullptr;
        },
        ._update = [](HashedObject& object, const Context&, State&, const Layout::Ptr&) {
            preview.update_parameter_picker(object);
        }
    });
    dyn::Modules::add(Modules::Module{
        ._name = image_module,
        ._apply = [](size_t, const glz::generic&, const Context&, State&, const Layout::Ptr& object) {
            static const auto image = [] {
                auto decoded = cv::imread(sample_image, cv::IMREAD_COLOR);
                if(decoded.empty())
                    throw InvalidArgumentException("Could not load the bundled preview image.");
                cv::cvtColor(decoded, decoded, cv::COLOR_BGR2RGBA);
                return Image::Make(decoded);
            }();
            object.to<ExternalImage>()->set_source(Image::Make(*image));
        }
    });
    preview.layout.context.custom_elements["video"] = std::make_unique<CustomElement>(
        "video",
        [](LayoutContext& layout) -> Layout::Ptr {
            const auto frame_seconds = layout.get(0.1, "frame_seconds");
            const auto alpha = layout.get(1.0, "alpha");
            return Layout::Ptr(new PreviewVideo(frame_seconds, alpha));
        },
        [](Layout::Ptr& object, const Context& context, State& state, PatternMapType& patterns) {
            auto* video = object.to<PreviewVideo>();
            if(auto frame_seconds = patterns.find("frame_seconds");
               frame_seconds != patterns.end())
            {
                video->set_frame_seconds(Meta::fromStr<double>(frame_seconds->second.realize(context, state)));
            }
            if(auto alpha = patterns.find("alpha");
               alpha != patterns.end())
            {
                video->set_opacity(Meta::fromStr<double>(alpha->second.realize(context, state)));
            }
            return false;
        });

    IMGUIBase base("Commons Layout Preview", Size2{1024, 800},
        [&window](DrawStructure& graph) {
            preview.update(graph, window);
            return true;
        },
        [](DrawStructure&, const Event&) {});
    window = &base;
    preview.layout.base = window;
    base.loop();
    return 0;
}
