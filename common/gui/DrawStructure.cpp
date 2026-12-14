#include "DrawStructure.h"
#include "DrawSFBase.h"
#include <gui/types/StaticText.h>
#include <gui/types/Button.h>
#include <misc/GlobalSettings.h>
#include <gui/Passthrough.h>

namespace cmn::gui {
    static constexpr Float2_t pointer_drag_threshold = 5;

    struct ErrorMessage {
        std::chrono::time_point<std::chrono::system_clock> time, last;
        std::string msg;
        gui::Color clr;
        
        Float2_t alpha;
        
        ErrorMessage() : time(std::chrono::system_clock::now()), last(time), alpha(1.0f) {}
        bool active() const {
            std::chrono::duration<Float2_t> d = std::chrono::system_clock::now() - time;
            auto d_ = std::chrono::duration_cast<std::chrono::milliseconds>(d).count() / 1000_F;
            if(d_ > 5) {
                return false;
            }
            return true;
        }
        void update() {
            if(!active()) {
                std::chrono::duration<Float2_t> d = std::chrono::system_clock::now() - last;
                auto d_ = std::chrono::duration_cast<std::chrono::milliseconds>(d).count() / 1000_F;
                
                alpha -= 0.25_F * d_;
                clr.a = (uint8_t)saturate(255_F * alpha);
            }
            
            last = std::chrono::system_clock::now();
        }
    };

    //! Securing usage of error_messages
    static auto error_message_lock = new std::recursive_mutex;

    //! Saves recent error messages for display
    static auto error_messages = new std::vector<ErrorMessage>;

    //! the errorlog debug callback to be released
    static void* debug_callback = nullptr;

    void deinit_errorlog() {
        set_debug_callback(nullptr);
        //throw std::invalid_argument("implement.");
        //if(debug_callback)
        //    DEBUG::UnsetDebugCallback(debug_callback);
        debug_callback = nullptr;
    }

    void init_errorlog() {
        //!TODO: Error log not implemented
        debug_callback = set_debug_callback([](PrefixLiterals::Prefix type, const std::string& msg, bool force_callback)
        {
            std::lock_guard lock(*error_message_lock);
            ErrorMessage obj;
            obj.msg = msg;
            switch (type) {
                case PrefixLiterals::EXCEPT:
                case PrefixLiterals::ERROR_PREFIX:
                    obj.clr = Red;
                    break;
                    
                case PrefixLiterals::WARNING:
                    obj.clr = Yellow;
                    break;
                case PrefixLiterals::INFO:
                    if(!force_callback)
                        return;
                    obj.clr = gui::Color(150, 225, 255, 255);
                    break;
                    
                default:
                    obj.clr = White;
                    break;
            }
            
            if(error_messages->size()+1 >= 10)
                error_messages->erase(error_messages->begin());
            error_messages->push_back(obj);
        });
    }

    void DrawStructure::draw_log_messages(Bounds screen) {
        if (screen.empty()) {
            auto scale = this->scale().reciprocal();
            //cmn::Print("scale: ", scale, " dims: ", Size2(this->width(), this->height()));
            //scale = Vec2(1);
            auto dim = Size2(this->width(), this->height()).mul(scale * gui::interface_scale());
            screen = Bounds(Vec2(), dim);
        }

        SectionGuard guard(*this, "log_messages()");
        //guard._section->set_scale(scale().reciprocal());
        
        {
            std::lock_guard lock(*error_message_lock);
            
            Vec2 pos = screen.pos() + Vec2(screen.width - 10, 0);
            for (size_t i=min(size_t(20), error_messages->size()); i>0; i--) {
                auto &e = error_messages->at(i-1);
                
                const size_t max_chars = 150;
                if(e.msg.length() > max_chars) {
                    for(size_t i=0; i<e.msg.length();) {
                        size_t next = i;
                        for (size_t j=min(e.msg.length()-1, i+max_chars); j>i+max_chars/2; --j) {
                            if(e.msg.at(j) == '-' || e.msg.at(j) == ' ') {
                                next = j;
                                break;
                            }
                        }
                        
                        if(next <= i) {
                            next += max_chars;
                        }
                        
                        auto sub = e.msg.substr(i, min(e.msg.length() - i, next - i));
                        auto t = text(Str{sub}, Loc(pos), TextClr{e.clr}, Font_t(0.5f, Align::Right), Scale(scale().reciprocal()));
                        pos.y += t->global_bounds().height;
                        
                        i = next;
                    }
                    
                } else {
                    auto t = text(Str{e.msg}, Loc(pos), TextClr{e.clr}, Font_t(0.5f, Align::Right), Scale(scale().reciprocal()));
                    pos.y += t->global_bounds().height;
                }
                
                e.update();
                
                if(e.alpha <= 0)
                    error_messages->erase(error_messages->begin() + int64_t(i - 1));
            }
        }
    }

    void Dialog::set_custom_element(derived_ptr<Entangled> &&e) {
        _custom = std::move(e);
        this->set_dirty();
    }

void Dialog::set_closed() {
    _closed = true;
    if(parent()) {
        parent()->set_dirty();
        if(parent()->stage()) {
            parent()->stage()->hovered_object() = nullptr;
            parent()->stage()->selected_object() = nullptr;
            parent()->stage()->set_dirty(nullptr);
        }
    }
}
    
    Dialog::Dialog(DrawStructure& d, std::function<bool(Result)>&& callback, const std::string &text, const std::string& title, const std::string& okay, const std::string& abort, const std::string& second, const std::string& third, const std::string& fourth)
      : _closed(false),
        _graph(d),
        _title_bg(FillClr{White.alpha(100)}),
        _text(new StaticText(attr::Str(text), Loc(250, 140), SizeLimit(700, 500), Font_t(0.75f))),
        _title(new StaticText(attr::Str(title), SizeLimit(700, 0), Font_t(0.85f, Style::Bold), Margins{0, -5, 0, 5})),
_okay(Button::MakePtr(attr::Str(okay),  abort.empty() ? CornerFlags_t::All : CornerFlags_t::Left())),
_abort(abort.empty() ? nullptr : Button::MakePtr(attr::Str(abort), CornerFlags_t::Right())),
_second(second.empty() ? nullptr : Button::MakePtr(attr::Str(second),  CornerFlags_t::Square())),
_third(third.empty() ? nullptr : Button::MakePtr(attr::Str(third),  CornerFlags_t::Square())),
_fourth(fourth.empty() ? nullptr : Button::MakePtr(attr::Str(fourth),  CornerFlags_t::Square())),
_buttons(new HorizontalLayout{Margins{-1,0,0,0}}),
        _layout(std::vector<Layout::Ptr>{_text, _buttons}),
        _callback(std::move(callback))
    {
        set_name("Dialog");
        _layout.set(Margins(5, 5, 5, 5));
        set(ZIndex{100});
        
        const Float2_t margin = 20;
        _okay->set_size(Size2(_okay->text_dims().width + margin, 40));
        //_okay->set_size(Size2(gui::Base::default_text_bounds(strip_html(_okay->txt()), nullptr, _okay->font()).width + 20, 40));
        _okay->set_fill_clr(Color::blend(DarkCyan.exposure(0.5).alpha(110), Green.exposure(0.15)));
        if (_abort) {
            _abort->set_size(Size2(_abort->text_dims().width + margin, 40));
            //_abort->set_size(Size2(gui::Base::default_text_bounds(strip_html(_abort->txt()), nullptr, _abort->font()).width + 20, 40));
            _abort->set_fill_clr(Color::blend(DarkCyan.exposure(0.5).alpha(110), Red.exposure(0.2)));
        }
        
        if(_second)
            _second->set_size(Size2(_second->text_dims().width + margin, 40));
        //    _second->set_size(Size2(gui::Base::default_text_bounds(strip_html(_second->txt()), nullptr, _second->font()).width + 20, 40));
        if(_third)
            _third->set_size(Size2(_third->text_dims().width + margin, 40));
        //    _third->set_size(Size2(gui::Base::default_text_bounds(strip_html(_third->txt()), nullptr, _third->font()).width + 20, 40));
        if(_fourth)
            _fourth->set_size(Size2(_fourth->text_dims().width + margin, 40));
        //    _fourth->set_size(Size2(gui::Base::default_text_bounds(strip_html(_fourth->txt()), nullptr, _fourth->font()).width + 20, 40));

        _title_bg.set_bounds(Bounds(Vec2(5, 10), Size2(max(700, _layout.width() + 20), 60)));
        _layout.set_pos(_title_bg.pos() + Vec2(0, _title_bg.height()));
        _text->set_max_size(Size2(_title_bg.width() - 50, 0));
        
        std::vector<Layout::Ptr> buttons;
        if(_okay)
            buttons.push_back(_okay);
        if(_second)
            buttons.push_back(_second);
        if(_third)
            buttons.push_back(_third);
        if(_fourth)
            buttons.push_back(_fourth);
        if(_abort)
            buttons.push_back(_abort);
        _buttons->set_children(buttons);
        
        set(FillClr{DarkCyan.exposure(0.2f).alpha(220)});
        set(LineClr{Black});
        //set_background(DarkCyan.exposure(0.2f).alpha(220), Black);
        
        //_text->set_background(Transparent, Transparent);
        _text->reset_bg();
        _title->set_origin(Vec2(0.5));
        
        if(_abort) {
            _abort->on_click([this](auto) {
                _result = ABORT;
                if(_callback(_result)) {
                    set_closed();
                }
            });
        }
        
        set_clickable(true);
        add_event_handler(EventType::KEY, [this](Event e){
            if(e.key.pressed) {
                if(e.key.code == Codes::Return) {
                    _result = OKAY;
                    if(_callback(_result)) {
                        set_closed();
                    }
                } else if(e.key.code == Codes::Escape && _abort) {
                    _result = ABORT;
                    if(_callback(_result)) {
                        set_closed();
                    }
                }
            }
        });
        
        _okay->on_click([this](auto) {
            _result = OKAY;
            if(_callback(_result)) {
                set_closed();
            }
        });
        
        if(_second) {
            _second->on_click([this](auto) {
                _result = SECOND;
                if(_callback(_result)) {
                    set_closed();
                }
            });
        }
        
        if(_third) {
            _third->on_click([this](auto) {
                _result = THIRD;
                if(_callback(_result)) {
                    set_closed();
                }
            });
        }
        
        if(_fourth) {
            _fourth->on_click([this](auto) {
                _result = FOURTH;
                if(_callback(_result)) {
                    set_closed();
                }
            });
        }
    }

    void Dialog::set_okay_text(const std::string& text) {
        _okay->set_txt(text);
        _okay->set_size(Size2(_okay->text_dims().width + 20, _okay->height()));
    }

    void Dialog::update_sizes(DrawStructure& d) {
        Size2 size = Size2(d.width(), d.height());
        if(!d.dialog_window_size().empty()) {
            //cmn::Print("dialog ", d.dialog_window_size(), " vs. ", size);
            size = d.dialog_window_size();
        }
        
        //set_bounds(Bounds(Vec2(size*0.5), Size2(_title_bg.width() + 10,300)));
        //
        /*_text->set(LineClr{Blue});
        _text->set(FillClr{Red.alpha(50)});
        _layout.set(LineClr{Green});
        _buttons->set(LineClr{Purple});*/
        
        //_layout.update_layout();
        //_layout.update();
        //_text->update();
        
        //_layout.auto_size();
        //_buttons->auto_size();
        
        set(LineClr{0,0,0,200});
        set(FillClr{50,50,50,200});
        set_origin(Vec2(0.5));
        set_pos(size * 0.5);
        
        _layout.update();
        _layout.auto_size();
        if(_buttons)
            _buttons->auto_size();
        auto_size({5,10});
    }
    
    Dialog::~Dialog() {
        set_closed();
        /*delete _okay;
        if(_abort)
            delete _abort;
        if(_text)
            delete _text;*/
    }
    
    void Dialog::set_parent(SectionInterface* parent) {
        Entangled::set_parent(parent);
        
        if(parent && parent->stage()) {
            parent->stage()->select(this);
            update_sizes(*parent->stage());
        }
    }
    
    void Dialog::update() {
        if(_custom && _layout.children().size() == 2) {
            std::vector<Layout::Ptr> children{_text, _custom, _buttons};
            _layout.set_children(children);
            //_layout.auto_size();
        }
        
        OpenContext([this]{
            advance_wrap(_title_bg);
            //d.wrap_object(*_text);
            advance_wrap(*_title);
            advance_wrap(_layout);
        });
        
        update_sizes(_graph);
        
        _layout.set_origin(Vec2(0.5f, 0));
        _layout.set_pos(Vec2(0.5f * width(), _layout.pos().y));
        _title->set_pos(_title_bg.size() * 0.5f + Vec2(0, _title_bg.height() * 0.2f));
        
        _layout.set_policy(gui::VerticalLayout::Policy::CENTER);
        _buttons->set_policy(gui::HorizontalLayout::Policy::CENTER);
        
        //set_size(Size2(width(), _layout.height() + _layout.pos().y + 10));
        //set_scale(_graph.scale().reciprocal() / gui::interface_scale());
                //d.wrap_object(*_okay);
        //if(_abort)
        //    d.wrap_object(*_abort);
    }
    
    DrawStructure::~DrawStructure() {
        //auto guard = GUI_LOCK(_lock);
        //cmn::Print("* Deselecting ", hex(_selected_object));
        _selected_object = _hovered_object = _mdown_object = nullptr;
        _pointer_gesture.reset();
        _active_section = nullptr;
        _root.set_stage(NULL);
        clear();
    }

    void DrawStructure::update_dialogs() {
        if(!_dialogs.empty()) {
            Size2 size = Size2(width(), height());
            if(!dialog_window_size().empty())
                size = dialog_window_size();
            
            rect(Box(Vec2(size) * 0.5, size), FillClr{Black.alpha(200)}, LineClr{Red}, Origin{0.5}, Clickable{true}, CornerFlags_t{false, false, true, true}, ZIndex{100});
            wrap_object(*_dialogs.front());
        }
        
        if(!_dialogs.empty() && _dialogs.front()->is_closed()) {
            _dialogs.pop_front();
            set_dirty(nullptr);
        }
    }

void DrawStructure::close_dialogs() {
    //auto guard = GUI_LOCK(lock());
    if(!_dialogs.empty() && _dialogs.front())
        _dialogs.front()->set_closed();
    _dialogs.clear();
    update_dialogs();
    set_dirty(nullptr);
}

bool DrawStructure::has_open_dialogs() const {
    return std::ranges::any_of(_dialogs, [](const auto& dialog) {
        return not dialog->is_closed();
    });
}
    
std::optional<std::shared_ptr<Dialog>> DrawStructure::_dialog(std::function<bool(Dialog::Result)>&& callback, const std::string &text, const std::string& title, const std::string& okay, const std::string& abort, const std::string& second, const std::string& third, const std::string& fourth)
{
    if(has_open_dialogs())
        return std::nullopt;
    //auto guard = GUI_LOCK(_lock);
    auto d = std::shared_ptr<Dialog>(new Dialog{
        *this,
        std::move(callback),
        text,
        title,
        okay,
        abort,
        second,
        third,
        fourth
    });
    
    //d->set_scale(scale().reciprocal());
    _dialogs.emplace_back(d);
    set_dirty(nullptr);
    return d;
}

std::optional<std::shared_ptr<Dialog>> DrawStructure::dialog(const std::string &text, const std::string& title, const std::string& okay, const std::string& abort, const std::string& second, const std::string& third, const std::string& fourth)
{
    std::function<bool(Dialog::Result)> fn = [](Dialog::Result)->bool{return true;};
    return _dialog(std::move(fn), text, title, okay, abort, second, third, fourth);
}
    
    Vertices* DrawStructure::vertices(const std::vector<Vec2> &points, const gui::Color &color, PrimitiveType type) {
        std::vector<Vertex> array;
        array.resize(points.size());
        for(size_t i=0; i<points.size(); i++)
            array[i] = Vertex(points[i], color);
        
        return static_cast<Vertices*>(add_object(new Vertices(array, type, Vertices::TRANSPORT)));
    }
    
    Vertices* DrawStructure::vertices(const std::vector<Vertex> &points, PrimitiveType type) {
        return static_cast<Vertices*>(add_object(new Vertices(points, type, Vertices::TRANSPORT)));
    }
    
    ExternalImage* DrawStructure::image(const Vec2 &pos, ExternalImage::Ptr&& image, const Vec2& scale, const Color& color) {
        if(!image) {
            FormatWarning("Trying to add image that is nullptr.");
            return NULL;
        }
        if(image->empty()) {
            FormatWarning("Trying to add image with dimensions ", image->cols,"x",image->rows,".");
            return NULL;
        }
        
        return create<Type::data::values::IMAGE, ExternalImage>(std::move(image), pos, scale, color);
        //return static_cast<ExternalImage*>(add_object(new ExternalImage(std::move(image), pos, scale, color)));
    }
    
    /*Drawable* DrawStructure::_add_object(gui::Drawable *ptr) {
        if(ptr->type() == Type::SECTION)
            throw U_EXCEPTION("Cannot add Section using add_object. Use wrap_object instead.");
        
        if(!_active_section)
            begin_section("root");
        
        return _active_section->add(ptr);
    }*/

    void DrawStructure::register_end_object(gui::Drawable& d) {
        std::unique_lock guard(_end_object_mutex);
        _end_objects.insert(&d);
    }

    void DrawStructure::unregister_end_object(gui::Drawable& d) {
        {
            std::unique_lock guard(_end_object_mutex);
            auto it = _end_objects.find(&d);
            if(it != _end_objects.end())
                _end_objects.erase(it);
        }
        
        for(auto it = _root.children().begin(); it != _root.children().end(); ++it)
            if(*it == &d) {
                _root.remove_child(&d);
                break;
            }
    }
    
    void DrawStructure::wrap_object(gui::Drawable& d) {
        if(!_active_section)
            begin_section("root");
        
        return _active_section->wrap_object(&d);
    }

    void DrawStructure::clear_hover() {
        do_hover(NULL);
    }
    
    void DrawStructure::update_hover() {
        if(captured_drag_target())
            return;

        // triggered by hovered drawable if its size is changed,
        // or if it is moved
        auto d = find(
            _mouse_position.x,
            _mouse_position.y,
            pointer::Events::Hover);
        if(d != _hovered_object) {
            Event e(HOVER);
            e.hover.x = _mouse_position.x;
            e.hover.y = _mouse_position.y;
            e.hover.hovered = true;
            
            do_hover(d, e);
        }
    }
    
    bool DrawStructure::remove_wrapped(gui::Drawable *d) {
        return _root.remove_wrapped(d);
    }
    
    void DrawStructure::Print(const Base* base) {
        auto str = _root.toString(base);
        cmn::Print("String\n", str);
        cmn::Print("Length: ", collect().size());
    }
    
    std::vector<Drawable*> DrawStructure::collect() {
        while(not _next_cycle.empty()) {
            auto front = std::move(_next_cycle.front());
            _next_cycle.pop();
            
            front(*this);
        }
        
        _root.update_bounds();
        //update_hover();
        return _root.collect();
    }
    
    Section* DrawStructure::begin_section(const std::string& name, bool reuse) {
        if(!_active_section && name != "root") {
            push_section(&_root);
            //if(_root._index)
            //    _root.begin();
        }
        
        Section *s = NULL;
        if(_active_section && !(s = _active_section->find_section(name))) {
            if(&_root != _active_section
               && (s = _root.find_section(name)) != NULL)
                throw U_EXCEPTION("Cannot add section ",name," twice.");
            
            Section *section = new Section(this, _active_section, name);
            _active_section->add(section);
            s = section;
            
        } else {
            if(!s)
                s = &_root;
            if(contains(_sections, s))
                throw U_EXCEPTION("Cannot add section ",name," twice.");
            
            if(s->parent()) {
                assert(s->parent()->type() == Type::SECTION);
                auto parent = static_cast<Section*>(s->parent());
                
                auto it = std::find(parent->children().begin(), parent->children().end(), s);
                if(it != parent->children().end()) {
                    if(it != parent->children().begin() + (int64_t)parent->_index) {
                        if(parent->_index >= size_t(it - parent->children().begin())) {
                            parent->_index--;
                        }
                        parent->children().erase(it);
                        
                        parent->children().insert(parent->children().begin() + (int64_t)parent->_index, s);
#ifndef NDEBUG
                        cmn::Print("Moved section ",name," (",parent->_index,")");
#endif
                    }
                    
                    parent->_index++;
                }
            }
        }
        
        push_section(s, reuse);
        
        return s;
    }
    
    void DrawStructure::erase(gui::Drawable *d) {
        auto references = [d](Drawable* target) {
            return target && target->is_child_of(d);
        };
        if(_pointer_gesture
           && (references(_pointer_gesture->drag_target)
               || references(_pointer_gesture->press_target)
               || (!_pointer_gesture->captured && references(_mdown_object))))
            clear_pointer_gesture();

        if(_selected_object 
           && (_selected_object == d || _selected_object->is_child_of(d)))
        {
            //cmn::Print("* Deselecting erase ", hex(d));
            _selected_object = nullptr;
        }
        
        if(_hovered_object 
           && (_hovered_object == d || _hovered_object->is_child_of(d)))
            _hovered_object = nullptr;
        
        if(_mdown_object
           && (_mdown_object == d ||
               _mdown_object->is_child_of(d)))
        {
            _mdown_object->set_pointer_interaction(false);
            _mdown_object = nullptr;
        }
    }
    
    void DrawStructure::finalize_section(const std::string& name) {
        if(!_active_section)
            throw U_EXCEPTION("No sections to be ended (",name,").");
        
        pop_section();
    }
    
    void DrawStructure::finalize_section(const gui::Section *section) {
        UNUSED(section);
        assert(_active_section == section);
        pop_section();
    }
    
    Drawable* DrawStructure::find(
        Float2_t x,
        Float2_t y,
        pointer::Events events)
    {
        _root.update_bounds();
        results.clear();
        _root.find(x, y, results, events);
        
        int64_t Z = -1;
        Drawable* found = nullptr;
        for(auto ptr : results) {
            if(!found || ptr->z_index() > Z) {
                Z = ptr->z_index();
                found = ptr;
            }
        }
        return found;
    }

    Drawable* DrawStructure::captured_drag_target() const {
        return _pointer_gesture && _pointer_gesture->captured
            ? _pointer_gesture->drag_target
            : nullptr;
    }

    void DrawStructure::begin_drag_capture(Drawable* target, const Vec2& down_position) {
        if(not target)
            return;

        auto* press_target = _pointer_gesture
            ? _pointer_gesture->press_target
            : target;
        if(_pointer_gesture && !_pointer_gesture->captured && _mdown_object) {
            _mdown_object->set_pointer_interaction(false);
            _mdown_object = nullptr;
        }

        _pointer_gesture = PointerGesture{
            .drag_target = target,
            .press_target = press_target,
            .captured = true
        };

        target->set_pointer_interaction(true, down_position);
        // Capture is exclusive: crossed objects must not retain or receive hover.
        clear_hover();
    }

    Drawable* DrawStructure::dispatch_captured_drag(Float2_t x, Float2_t y) {
        auto* target = captured_drag_target();
        if(not target || _is_system_pressed())
            return target;

        auto pos = target->global_transform()
                         .getInverse()
                         .transformPoint(Vec2(x, y));
        auto delta = pos - target->relative_drag_start();

        if(target->draggable()) {
            target->set_pos(target->pos() + delta);
            pos = target->pos();
        }

        // DRAG also represents non-moving "drag-on" actions.
        auto handlers = target->_event_handlers.find(EventType::DRAG);
        if(handlers != target->_event_handlers.end()) {
            Event drag(EventType::DRAG);
            drag.drag.x = pos.x;//target->pos().x;
            drag.drag.y = pos.y;//target->pos().y;
            drag.drag.rx = delta.x;
            drag.drag.ry = delta.y;
            for(auto& handler : handlers->second)
                (*handler)(drag);
        }

        return target;
    }

    void DrawStructure::clear_pointer_gesture() {
        auto gesture = std::exchange(_pointer_gesture, std::nullopt);
        if(not gesture)
            return;

        if(not gesture->captured && _mdown_object) {
            _mdown_object->set_pointer_interaction(false);
            _mdown_object = nullptr;
        }
        if(gesture->drag_target)
            gesture->drag_target->set_pointer_interaction(false);
    }
    
    Drawable* DrawStructure::mouse_move(Float2_t x, Float2_t y) {
        _mouse_position.x = x;
        _mouse_position.y = y;

        for(auto& press : _pointer_presses) {
            if(press
               && not press->exceeded_drag_threshold
               && (Vec2(x, y) - press->down_position).sqlength()
                    > pointer_drag_threshold * pointer_drag_threshold)
            {
                press->exceeded_drag_threshold = true;
            }
        }

        if(captured_drag_target())
            return dispatch_captured_drag(x, y);

        if(_pointer_gesture && !_pointer_gesture->captured
           && _pointer_gesture->drag_target)
        {
            const auto gesture = *_pointer_gesture;
            // A split click/drag gesture remains provisional until this threshold.
            if(not _is_system_pressed()
               && _pointer_presses[0]
               && _pointer_presses[0]->exceeded_drag_threshold)
            {
                begin_drag_capture(gesture.drag_target, gesture.down_position);
                return dispatch_captured_drag(x, y);
            }
        }
        
        auto d = find(x, y, pointer::Events::Hover);
        Event e(HOVER);
        e.hover.x = x;
        e.hover.y = y;
        e.hover.hovered = d != nullptr;
        
        do_hover(d, e);
        
        return d;
    }
    
    Drawable* DrawStructure::mouse_down(bool left_button, bool system) {
        const auto button_index = left_button ? 0u : 1u;
        const bool first_set = not mouse_state[button_index];
        mouse_state[button_index] = true;
        
        Float2_t x = _mouse_position.x, y = _mouse_position.y;
        if(first_set) {
            _pointer_presses[button_index] = PointerPress{
                .down_position = Vec2(x, y)
            };
        }
        auto d = find(x, y, pointer::Events::Click);
        assert(not d || d->is_child_of(&_root));
        
        if(not first_set
           && d != _mdown_object)
        {
            return nullptr; /// dont send if we moved the mouse while clicking the button
        }
        
        Event e(HOVER);
        e.hover.x = x;
        e.hover.y = y;
        
        auto* hover_target = find(x, y, pointer::Events::Hover);
        e.hover.hovered = hover_target != nullptr;
        do_hover(hover_target, e);

        Drawable* drag_target = nullptr;
        if(first_set && left_button) {
            clear_pointer_gesture();

            drag_target = find(x, y, pointer::Events::Drag);
            // Default-All click children retain the legacy draggable-ancestor path.
            if(drag_target && drag_target == d) {
                do {
                    auto handlers = drag_target->_event_handlers.find(EventType::DRAG);
                    if(drag_target->does_receive(pointer::Events::Drag)
                       && (drag_target->draggable()
                           || (handlers != drag_target->_event_handlers.end()
                               && !handlers->second.empty())))
                    {
                        break;
                    }
                    drag_target = drag_target->parent();
                } while(drag_target);
            }

            if(drag_target && drag_target != d) {
                // Arm both visuals, but defer click dispatch and selection.
                _pointer_gesture = PointerGesture{
                    .drag_target = drag_target,
                    .press_target = d,
                    .down_position = Vec2(x, y)
                };
                _mdown_object = d;

                if(d)
                    d->set_pointer_interaction(true);
                drag_target->set_pointer_interaction(true);
                return d ? d : drag_target;
            }
        }

        select(d);
        
        if(first_set) {
            _mdown_object = d;
        }
        
        if(d) {
            d->mdown(x, y, left_button, system); // ? dragging

            if(_mdown_object == d
               && first_set
               && left_button
               && not system
               && drag_target == d)
            {
                begin_drag_capture(drag_target, Vec2(x, y));
            }
        }
        
        return _mdown_object == d ? d : nullptr;
    }
    
    Drawable* DrawStructure::mouse_up(bool left_button, bool system) {
        const auto button_index = left_button ? 0u : 1u;
        mouse_state[button_index] = false;
        const auto press = std::exchange(
            _pointer_presses[button_index],
            std::nullopt);
        const bool remained_click =
            press && not press->exceeded_drag_threshold;

        Float2_t x = _mouse_position.x, y = _mouse_position.y;
        auto release_selected = [&](bool left) {
            if(not _mdown_object || not _selected_object)
                return;

            auto* release_target = find(x, y, pointer::Events::Click);
            _selected_object->mup(
                x, y, left,
                remained_click
                && release_target
                && _mdown_object == release_target
                && release_target->is_child_of(_selected_object), system);
        };

        if(left_button && captured_drag_target()) {
            release_selected(true);
            auto* result = _pointer_gesture
                ? (_pointer_gesture->press_target
                    ? _pointer_gesture->press_target
                    : _pointer_gesture->drag_target)
                : nullptr;
            clear_pointer_gesture();
            _mdown_object = nullptr;
            mouse_move(x, y);
            return result;
        }

        if(left_button && _pointer_gesture && !_pointer_gesture->captured) {
            // Below the threshold, commit the deferred underlying click.
            const auto gesture = std::exchange(_pointer_gesture, std::nullopt);
            if(gesture->drag_target)
                gesture->drag_target->set_pointer_interaction(false);

            auto* click_target = _mdown_object;
            if(click_target)
                select(click_target);
            if(click_target
               && _selected_object == click_target)
            {
                _mdown_object = click_target;
                click_target->mdown(
                    gesture->down_position.x,
                    gesture->down_position.y,
                    true, system);
            }
            if(click_target
               && _mdown_object == click_target)
            {
                auto* release_target = find(x, y, pointer::Events::Click);
                click_target->mup(
                    x,
                    y,
                    true,
                    remained_click
                    && release_target == click_target, system);
            }

            _mdown_object = nullptr;
            mouse_move(x, y);
            return _selected_object;
        }

        if(_selected_object && (not left_button || _mdown_object)) {
            release_selected(left_button);
        }
        
        _mdown_object = nullptr;
        if(left_button && not _hovered_object)
            mouse_move(x, y);
        return _selected_object;
    }
    
    bool DrawStructure::is_mouse_down(int button) const {
        if(button == 0)
            return mouse_state[0];
        else if(button == 1)
            return mouse_state[1];
        throw InvalidArgumentException("This is an invalid button.");
    }

bool DrawStructure::event(Event e) {
    try {
        return _event(e);
    } catch(...) {
        if(_event_exception_handler) {
            return _event_exception_handler(e, std::current_exception());
        } else {
            throw;
        }
    }
    return false;
}

std::optional<std::source_location> DrawStructure::has_event_exception_handler() const {
    if(_event_exception_handler)
        return _event_exception_source;
    return std::nullopt;
}

void DrawStructure::clear_event_exception_handler(std::source_location source) {
    if(not _event_exception_source) {
        throw InvalidArgumentException("No source registered when trying to unregister ", source.file_name(),":",source.line());
    }
    if(::operator!=(_event_exception_source.value(), source)) {
        throw InvalidArgumentException("Source ", source.file_name(), ":",source.line()," is not the registered source (", _event_exception_source->file_name(),":", _event_exception_source->line(),").");
    }
    _event_exception_source.reset();
    _event_exception_handler = nullptr;
}

    bool DrawStructure::_event(Event e) {
        //auto lock = GUI_LOCK(_lock);
        Drawable* d = NULL;

        switch(e.type) {
            case MMOVE: {
                const Float2_t interface_scale = gui::interface_scale();
                
                Event hover(EventType::HOVER);
                hover.hover.x = e.move.x / scale().x * interface_scale;
                hover.hover.y = e.move.y / scale().y * interface_scale;
                
                d = mouse_move(hover.hover.x, hover.hover.y);
                set_dirty(NULL);
                break;
            }
            case MBUTTON: {
                /// < emscripten > 
                /// this is to allow touch interactions within the web version
                /// if we do not also add a mmove event before the click, it will just
                /// put the click where the last mouse move was.
                const Float2_t interface_scale = gui::interface_scale();
                
                Event hover(EventType::HOVER);
                hover.hover.x = e.mbutton.x / scale().x * interface_scale;
                hover.hover.y = e.mbutton.y / scale().y * interface_scale;
                
                (void)mouse_move(hover.hover.x, hover.hover.y);
                /// < emscripten >
                
                if(e.mbutton.pressed)
                    d = mouse_down(e.mbutton.button == 0, e.mbutton.system);
                else
                    d = mouse_up(e.mbutton.button == 0, e.mbutton.system);
                break;
            }
            case KEY:
                if(e.key.pressed)
                    return key_down((Codes)e.key.code, e.key.shift);
                else
                    return key_up((Codes)e.key.code, e.key.shift);
                break;
            case TEXT_ENTERED:
                return text_entered(e.text.c);
                
            case SCROLL:
#if __linux__ || WIN32
                e.scroll.dx *= 15;
                e.scroll.dy *= 15;
#endif
                d = scroll(Vec2(e.scroll.dx, e.scroll.dy));
                break;
            default:
                break;
        }

        return d != NULL;
    }
    
    void DrawStructure::select(Drawable* d) {
        if(d == _selected_object)
            return;
        
        assert(not d || d->is_child_of(&_root));
        Drawable * parent = NULL;
        Drawable * previous = _selected_object;
        //cmn::Print(" * instead of ", hex(previous), " now selecting ", hex(d));
        _selected_object = d;
        
        for(auto* p = previous;
            p && (!d || !d->is_child_of(p));
            p = p->parent())
        {
            if(p->pressed())
                p->mup(0, 0, true, false, _is_system_pressed());
            p->deselect();
        }
        
        if(d) {
            d->select();
        }
    }
    
    bool DrawStructure::key_down(Codes code, bool shift) {
        pressed_keys.insert(code);
        
        if(_selected_object) {
            Event e(KEY);
            e.key = {code, true, shift};
            auto o = _selected_object;
            while(o != nullptr) {
                if(o->kdown(e)) {
                    return true;
                }
                o = o->parent();
            }
        }
        
        return false;
    }
    
    bool DrawStructure::key_up(Codes code, bool shift) {
        if(pressed_keys.count(code))
            pressed_keys.erase(code);
        
        if(_selected_object) {
            Event e(KEY);
            e.key = {code, false, shift};
            auto o = _selected_object;
            while(o != nullptr) {
                if(o->kup(e)) {
                    return true;
                }
                o = o->parent();
            }
            //return _selected_object->kup(e);
        }
        
        return false;
    }
    
    bool DrawStructure::is_key_pressed(Codes code) const {
        return pressed_keys.count(code);
    }

bool DrawStructure::_is_system_pressed() const {
#if defined(__EMSCRIPTEN__)
    if(detail::uses_command_modifier())
        return is_key_pressed(Codes::LSystem) || is_key_pressed(Codes::RSystem);
    return is_key_pressed(Codes::LControl) || is_key_pressed(Codes::RControl);
#elif defined(__APPLE__)
    return is_key_pressed(Codes::LSystem) || is_key_pressed(Codes::RSystem);
#else
    return is_key_pressed(Codes::LControl) || is_key_pressed(Codes::RControl);
#endif
}

    bool DrawStructure::is_system_pressed(Event e) const {
        if(e.type == EventType::MBUTTON)
        {
            return e.mbutton.system || _is_system_pressed();
        }
        return _is_system_pressed();
    }
    
    bool DrawStructure::text_entered(char c) {
        if(_selected_object) {
            Event e(TEXT_ENTERED);
            e.text = {c};
            return _selected_object->text_entered(e);
        }
        
        return false;
    }
    
    Drawable* DrawStructure::scroll(const Vec2& delta) {
        std::vector<Drawable*> results;
        _root.find(
            mouse_position().x,
            mouse_position().y,
            results,
            pointer::Events::Scroll);
        
        Event e(SCROLL);
        e.scroll.dx = delta.x;
        e.scroll.dy = delta.y;
        
        for(auto r : results) {
            auto* handled = r->scroll(e);
            if(handled) {
                update_hover();
                return handled;
            }
        }
        
        return nullptr;
    }
    
    Drawable* DrawStructure::find(const std::string& name) {
        return _root.find(name);
    }
    
    void DrawStructure::all_changed() {
        std::queue<SectionInterface*> q;
        q.push(&_root);
        
        while(!q.empty()) {
            auto ptr = q.front();
            q.pop();
            
            ptr->set_bounds_changed();
            
            apply_to_objects(ptr->children(), [&q](auto c) {
                c->set_bounds_changed();
                
                if(c->type() == Type::SECTION || c->type() == Type::ENTANGLED) {
                    q.push(static_cast<SectionInterface*>(c));
                }
            });
        }
    }
    
    void DrawStructure::set_dirty(const Base* base) {
        if(!base) {
            _root.set_dirty();
            return;
        }
        
        auto cache = _root.cached(base);
        if(cache)
            cache->set_changed(true);
        else
            _root.insert_cache(base, std::make_unique<CacheObject>());
    }

    void DrawStructure::set_size(const Size2& size) {
        _width = narrow_cast<uint16_t>(size.width);
        _height = narrow_cast<uint16_t>(size.height);
    }

Size2 DrawStructure::dialog_window_size() const {
    return _dialog_window_size;
}

void DrawStructure::set_dialog_window_size(const Size2 &s) {
    _dialog_window_size = s;
}

Vec2 DrawStructure::scale() const {
    return _scale;
}

}
