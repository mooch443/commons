#pragma once
#include <commons.pc.h>
#include <misc/SpriteMap.h>
#include <gui/types/Textfield.h>
#include <gui/GuiTypes.h>
#include <gui/types/Button.h>
#include <gui/types/Dropdown.h>
#include <gui/types/ScrollableList.h>
#include <gui/types/Checkbox.h>
#include <gui/types/List.h>
#include <gui/types/TagList.h>
#include <file/PathArray.h>
#include <gui/types/Combobox.h>
#include <gui/GUITaskQueue.h>
#include <gui/Passthrough.h>
#include <gui/Dispatcher.h>
#include <misc/TooltipData.h>

namespace cmn::gui {
namespace dyn {

class LayoutContext;
struct State;

template<typename T, typename A>
concept takes_attribute = requires(T t, A a) {
    { t.set(a) } -> std::same_as<void>;
};

//sprite::Map& settings_map();

template<typename Derived, typename AttrType, typename = void>
struct has_set : std::false_type {};

template<typename Derived, typename AttrType>
struct has_set<Derived, AttrType, std::void_t<decltype(std::declval<Derived>().derived_set(std::declval<AttrType>()))>> : std::true_type {};

class CustomDropdown : public gui::Dropdown {
    GETTER_SETTER(std::function<void()>, update_callback);
    GETTER_SETTER(derived_ptr<StaticText>, preview);
public:
    using gui::Dropdown::Dropdown;

    void update() override;
    
    using gui::Dropdown::set;
    void set(FillClr clr) override {
        textfield()->set(clr);
    }
    void set(LabelFillClr_t clr) {
        Dropdown::set(clr);
        textfield()->set(FillClr{(Color)clr});
    }
    void set(SizeLimit limit) {
        if(_preview)
            _preview->set(limit);
    }
    
    Drawable* tooltip_object() override;
};

struct Dereference_t {
    bool value = false;
};

class LabeledField {
protected:
    mutable std::shared_ptr<std::mutex> _ref_mutex = std::make_shared<std::mutex>();
private:
    GETTER_PTR(GUITaskQueue_t*, gui){nullptr};
    TooltipData _docs;
    std::string _ref;
    sprite::Map* _local_settings{nullptr};
    //sprite::Reference _ref;
    cmn::CallbackFuture _callback_id;
    CallbackManagerImpl<void> _delete_callbacks;
    
protected:
    LabeledField(GUITaskQueue_t*, const std::string& name, sprite::Map*, std::function<void(std::string_view)> callback);
    auto enqueue(auto fn) {
        if(_gui) {
            return _gui->enqueue(std::forward<decltype(fn)>(fn));
        } else
            throw U_EXCEPTION("No gui set for enqueue.");
    }
    GETTER_NCONST(gui::derived_ptr<gui::Text>, text);
    //gui::derived_ptr<gui::HorizontalLayout> _joint;
    
public:
    sprite::Reference ref() const;
    std::string_view parameter_name() const noexcept { return _ref; }
    sprite::Map* local_settings() const noexcept { return _local_settings; }
    virtual TooltipData tooltip() const;
    virtual std::shared_ptr<Drawable> tooltip_object() const;
    
    auto register_delete_callback(auto&& fn) {
        return _delete_callbacks.registerCallback(std::forward<decltype(fn)>(fn));
    }
    
    LabeledField(GUITaskQueue_t*, const std::string& name, sprite::Map* local_settings = nullptr);
    virtual ~LabeledField();
    
    static consteval std::string_view class_name() { return "Field"; }
    std::string toStr() const;
    virtual void add_to(std::vector<Layout::Ptr>& v) {
        assert(_text != nullptr);
        if(_text->txt().empty())
            return;
        v.push_back(_text);
    }
    
    virtual void trigger_ref_update();
    virtual void update_ref_in_main_thread() {}
    void replace_ref(ParmName name);
    void replace_docs(TooltipData name);
    virtual Layout::Ptr representative() const { return _text; }
    virtual void set_description(std::string);
    
    //LabeledField(LabeledField&&) = default;
    LabeledField(const LabeledField&) = delete;
    
    LabeledField& operator=(const LabeledField&) = delete;
    //LabeledField& operator=(LabeledField&&) = default;
    
    virtual std::vector<Layout::Ptr> apply_set() const {
        return { representative() };
    }
    
    virtual bool is_property_allowed(const Layout::Ptr&, std::string_view) const {
        return true;
    }
    
    virtual void after_set_property(const Layout::Ptr&, std::string_view, std::function<std::string()>) const { }
    
    template<typename T>
    bool set(T attribute) {
        bool applied = false;
        for(auto &ptr : apply_set()) {
            if(not ptr || not is_property_allowed(ptr, ALIAS<T>))
                continue;
            applied = delegate_to_proper_type(attribute, ptr) || applied;
            after_set_property(ptr, ALIAS<T>, [&]() -> std::string
            {
                return Meta::toStr<typename T::base_type>(attribute);
            });
        }
        return applied;
    }
    
    static std::unique_ptr<LabeledField> Make(Dereference_t, GUITaskQueue_t*, std::string parm, State&, const LayoutContext&, bool invert = false);
    static std::unique_ptr<LabeledField> Make(Dereference_t, GUITaskQueue_t*, std::string parm, bool invert = false);
    static std::unique_ptr<LabeledField> Make(Dereference_t, GUITaskQueue_t*, std::string parm, sprite::Map*, bool invert = false);
    static std::unique_ptr<LabeledField> Make(Dereference_t, GUITaskQueue_t*, std::string parm, sprite::Map*, State&, const LayoutContext&, bool invert = false);
    
    template<typename T>
    static bool delegate_to_proper_type(const T& attribute, const Layout::Ptr& object)
    {
        if(not object)
            return false;
        
        if(object.is<Fallthrough>()) {
            return delegate_to_proper_type(attribute, object.to<Fallthrough>()->object());
        }
        
        // Existing base class set implementation
        if constexpr(takes_attribute<Drawable, T>) {
            object->set(attribute);
            return true;
        }

        switch (object->type()) {
            case Type::SECTION:
                if constexpr (takes_attribute<Section, T>) {
                    object.to<Section>()->set(attribute);
                }
                break;

            case Type::ENTANGLED:
                if constexpr (takes_attribute<Entangled, T>) {
                    object.to<Entangled>()->set(attribute);
                    return true;
                }
                else if (object.is<Button>()) {
                    if constexpr (takes_attribute<Button, T>) {
                        object.to<Button>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<Textfield>()) {
                    if constexpr (takes_attribute<Textfield, T>) {
                        object.to<Textfield>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<dyn::CustomDropdown>()) {
                    if constexpr (takes_attribute<dyn::CustomDropdown, T>) {
                        object.to<dyn::CustomDropdown>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<Dropdown>()) {
                    if constexpr (takes_attribute<Dropdown, T>) {
                        object.to<Dropdown>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<List>()) {
                    if constexpr (takes_attribute<List, T>) {
                        object.to<List>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<ScrollableList<>>()) {
                    if constexpr (takes_attribute<ScrollableList<>, T>) {
                        object.to<ScrollableList<>>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<ScrollableList<TextItem>>()) {
                    if constexpr (takes_attribute<ScrollableList<TextItem>, T>) {
                        object.to<ScrollableList<TextItem>>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<ScrollableList<DetailItem>>()) {
                    if constexpr (takes_attribute<ScrollableList<DetailItem>, T>) {
                        object.to<ScrollableList<DetailItem>>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<ScrollableList<DetailTooltipItem>>()) {
                    if constexpr (takes_attribute<ScrollableList<DetailTooltipItem>, T>) {
                        object.to<ScrollableList<DetailTooltipItem>>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<TagList>()) {
                    if constexpr (takes_attribute<TagList, T>) {
                        object.to<TagList>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<Checkbox>()) {
                    if constexpr (takes_attribute<Checkbox, T>) {
                        object.to<Checkbox>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<Combobox>()) {
                    if constexpr (takes_attribute<Combobox, T>) {
                        object.to<Combobox>()->set(attribute);
                        return true;
                    }
                }
                else if (object.is<Layout>()) {
                    if(object.is<FloatingLayout>()) {
                        if constexpr (takes_attribute<FloatingLayout, T>) {
                            object.to<FloatingLayout>()->set(attribute);
                            return true;
                        }
                    } else if(object.is<GridLayout>()) {
                        if constexpr (takes_attribute<GridLayout, T>) {
                            object.to<GridLayout>()->set(attribute);
                        }
                    } else {
                        if constexpr (takes_attribute<Layout, T>) {
                            object.to<Layout>()->set(attribute);
                            return true;
                        }
                    }
                }
                else if (object.is<StaticText>()) {
                    if constexpr (takes_attribute<StaticText, T>) {
                        object.to<StaticText>()->set(attribute);
                        return true;
                    }
                }
                break;
            case Type::CIRCLE:
                if constexpr (takes_attribute<Circle, T>) {
                    object.to<Circle>()->set(attribute);
                    return true;
                }
                break;
            case Type::RECT:
                if constexpr (takes_attribute<Rect, T>) {
                    object.to<Rect>()->set(attribute);
                    return true;
                }
                break;
            case Type::VERTICES:
                if constexpr (takes_attribute<VertexArray, T>) {
                    object.to<VertexArray>()->set(attribute);
                    return true;
                }
                break;
            case Type::LINE:
                if constexpr (takes_attribute<Line, T>) {
                    object.to<Line>()->set(attribute);
                    return true;
                }
                break;
            case Type::TEXT:
                if constexpr (takes_attribute<Text, T>) {
                    object.to<Text>()->set(attribute);
                    return true;
                }
                break;

            case Type::IMAGE:
                if constexpr (takes_attribute<ExternalImage, T>) {
                    object.to<ExternalImage>()->set(attribute);
                    return true;
                }
                break;

            default:
                break;
        }

        if (auto* d = object.to<Drawable>()) {
            if (attr::Dispatcher::instance().apply(*d, attribute))
                return true;
        }
        
        return false;
    }
};

struct LabeledCombobox : public LabeledField {
    gui::derived_ptr<Combobox> _combo;
    LabeledCombobox(GUITaskQueue_t*, const std::string& name, State&, const glz::generic& obj);
    void add_to(std::vector<Layout::Ptr>& v) override {
        LabeledField::add_to(v);
        v.push_back(_combo);
    }
    Layout::Ptr representative() const override { return _combo; }
    std::optional<std::string> highlighted_parameter() const;
    std::optional<std::string> selected_parameter() const;
    
    TooltipData tooltip() const override;
    std::shared_ptr<Drawable> tooltip_object() const override;
};
struct LabeledTextField : public LabeledField {
    gui::derived_ptr<gui::Textfield> _text_field;
    LabeledTextField(GUITaskQueue_t*, const std::string& name, const glz::generic& obj, sprite::Map* local_settings = nullptr);
    ~LabeledTextField();
    void add_to(std::vector<Layout::Ptr>& v) override {
        LabeledField::add_to(v);
        v.push_back(_text_field);
        assert(_text_field != nullptr);
    }
    void update_ref_in_main_thread() override;
    Layout::Ptr representative() const override { return _text_field; }
};
struct LabeledDropDown : public LabeledField {
    gui::derived_ptr<gui::Dropdown> _dropdown;
    LabeledDropDown(GUITaskQueue_t*, const std::string& name, const glz::generic& obj, sprite::Map* local_settings = nullptr);
    void add_to(std::vector<Layout::Ptr>& v) override {
        LabeledField::add_to(v);
        v.push_back(_dropdown);
    }
    void update_ref_in_main_thread() override;
    Layout::Ptr representative() const override { return _dropdown; }
};
struct LabeledList : public LabeledField {
    gui::derived_ptr<gui::List> _list;
    bool _invert{false};
    LabeledList(GUITaskQueue_t*, const std::string& name, const glz::generic& obj, bool invert = false, sprite::Map* local_settings = nullptr);
    void add_to(std::vector<Layout::Ptr>& v) override {
        LabeledField::add_to(v);
        v.push_back(_list);
    }
    void update_ref_in_main_thread() override;
    Layout::Ptr representative() const override { return _list; }
};
struct LabeledOptional : public LabeledField {
    std::unique_ptr<LabeledField> _value;
    gui::derived_ptr<Button> _create_button;
    gui::derived_ptr<Button> _reset_button;
    gui::derived_ptr<Entangled> _null_value;
    
    LabeledOptional(GUITaskQueue_t*, const std::string& name, const glz::generic& obj, sprite::Map* local_settings = nullptr);
    void add_to(std::vector<Layout::Ptr>& v) override {
        if(ref().get().optional_has_value()) {
            _value->add_to(v);
            v.push_back(_reset_button);
        } else {
            assert(_null_value != nullptr);
            v.push_back(_null_value);
        }
    }
    void update_ref_in_main_thread() override;
    Layout::Ptr representative() const override {
        if(ref().get().optional_has_value())
            return _value->representative();
        else
            return _null_value;
    }
    void set_description(std::string) override;
    std::vector<Layout::Ptr> apply_set() const override;
    bool is_property_allowed(const Layout::Ptr&, std::string_view) const override;
    void after_set_property(const Layout::Ptr&, std::string_view, std::function<std::string()>) const override;
    
    TooltipData tooltip() const override;
    std::shared_ptr<Drawable> tooltip_object() const override;
};

struct LabeledPath : public LabeledField {
    class FileItem {
        GETTER(file::Path, path);
        
    public:
        FileItem(const file::Path& path = "");
        
        Color base_color() const;
        Color color() const;
        operator std::string() const;
        bool operator!=(const FileItem& other) const {
            return _path != other._path;
        }
    };
    
    //std::mutex _file_mutex;
    //std::future<std::expected<std::vector<Dropdown::TextItem>, const char*>> _file_retrieval;
    std::shared_future<void> _current_function;
    std::shared_ptr<uint64_t> _folder_request = std::make_shared<uint64_t>(0);
    Drawable::callback_handle_t _select_handler;
    std::optional<std::function<std::optional<file::Path>()>> _should_reload;
    
    gui::derived_ptr<CustomDropdown> _dropdown;
    std::vector<FileItem> _names;
    std::vector<Dropdown::TextItem> _search_items;
    //std::set<file::Path, std::function<bool(const file::Path&, const file::Path&)>> _files;
    file::Path _path;
    std::optional<file::Path> _folder;
    std::function<bool(file::Path)> _validity;
    bool _edited{false};
    
    LabeledPath(GUITaskQueue_t*, std::string name, const std::string& desc, file::Path path, sprite::Map* local_settings = nullptr);
    ~LabeledPath();
    void commit_text();
    void add_to(std::vector<Layout::Ptr>& v) override {
        LabeledField::add_to(v);
        v.push_back(_dropdown);
    }
    void update_ref_in_main_thread() override;
    static std::vector<Dropdown::TextItem> updated_names(const std::set<file::Path>& paths);
    void change_folder(file::Path);
    Layout::Ptr representative() const override { return _dropdown; }
    static void asyncUpdateItems(std::weak_ptr<Dropdown>, std::vector<Dropdown::TextItem>&&);
    void asyncRetrieve(std::function<std::optional<file::Path>()>);
};

class LabeledPathArray : public LabeledField {
private:
    gui::derived_ptr<gui::VerticalLayout> _layout;
    gui::derived_ptr<CustomDropdown> _dropdown;
    std::optional<file::PathArray> bound_source() const;
    Drawable::callback_handle_t _select_handler;
    void commit_text(bool selected_item = false);

    struct Retrieval {
        std::string text;
        std::string parameter;
        std::optional<file::PathArray> bound;
        std::optional<file::PathArray> paths;
        std::vector<file::Path> matches;
        std::set<file::Path> folders;
    };
    std::weak_ptr<const Retrieval> _pending;
    std::optional<file::PathArray> _bound_source;
    std::optional<bool> _matched_patterns{false}; // Empty while the dropdown has no valid lookup result.
    const std::shared_ptr<std::atomic<uint64_t>> _ref_revision;
    uint64_t _display_revision{0};
    void updateDropdownItems(bool from_setting);
    static void retrieve(GUITaskQueue_t*, std::shared_ptr<Retrieval>, bool use_bound, std::function<void(const Retrieval&)> complete);
    void apply_retrieval(const Retrieval&);
    static void asyncUpdateItems(CustomDropdown&, const Retrieval&);
    LabeledPathArray(GUITaskQueue_t*, const std::string&, const LayoutContext*, sprite::Map*, std::shared_ptr<std::atomic<uint64_t>>);
    
public:
    using LiteralValueFilter = bool (*)(std::string_view parameter, std::string_view value);
    /// Register before creating fields. Literal values bypass filesystem completion.
    static void set_literal_value_filter(LiteralValueFilter);
    LabeledPathArray(GUITaskQueue_t*, const std::string& name, const LayoutContext*, sprite::Map* local_settings = nullptr);
    ~LabeledPathArray();

    void trigger_ref_update() override;
    void updateDropdownItems();
    bool has_pending_lookup() const noexcept { return not _pending.expired(); }
    void add_to(std::vector<Layout::Ptr>& v) override;
    void update_ref_in_main_thread() override;
    
    virtual std::vector<Layout::Ptr> apply_set() const override {
        return {
            Layout::Ptr(_dropdown)//,
            //Layout::Ptr(_staticText)
        };
    }
    Layout::Ptr representative() const override { return _dropdown; }
};

struct LabeledCheckbox : public LabeledField {
    gui::derived_ptr<gui::Checkbox> _checkbox;
    bool _invert{false};
    LabeledCheckbox(GUITaskQueue_t*, const std::string& name, const std::string& desc, const glz::generic&, bool invert = false, sprite::Map* local_settings = nullptr);
    ~LabeledCheckbox();
    void add_to(std::vector<Layout::Ptr>& v) override {
        //LabeledField::add_to(v);
        v.push_back(_checkbox);
    }
    void update_ref_in_main_thread() override;
    Layout::Ptr representative() const override { return _checkbox; }
    void set_description(std::string) override;
};

}
}
