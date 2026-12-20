#include "menu.h"

#include <gui/elements.h>
#include <gui/potenz_ui.h>
#include <assets_icons.h>
#include <furi.h>

#define TAG "Menu"

// Rate at which MenuModel::scroll_counter advances, i.e. how fast a long label scrolls
#define MENU_FRAME_INTERVAL_MS  POTENZ_UI_FRAME_MS
#define MENU_SCROLL_INTERVAL_MS (333)
// Room for a label in the built-in list, right of the icon
#define MENU_LABEL_WIDTH        (98)

// Plugin ABI - see MENU_STYLE_PLUGIN_API_VERSION in menu.h. Every field here is pointer-width, so
// sizeof alone cannot see a reorder; these pin the offsets a style actually reads. Fix the assert
// AND bump the version, or already-built styles read the wrong fields.
static_assert(
    offsetof(MenuItem, label) == 0 && offsetof(MenuItem, icon) == 4 && sizeof(MenuItem) == 20,
    "MenuItem layout and stride are plugin ABI");
static_assert(
    offsetof(MenuModel, items) == 0 && offsetof(MenuModel, count) == 4 &&
        offsetof(MenuModel, position) == 8 && offsetof(MenuModel, scroll_counter) == 12 &&
        offsetof(MenuModel, offset) == 16 && sizeof(MenuModel) == 24,
    "MenuModel layout is plugin ABI - appending is compatible, moving a field is not");

// MenuModel must stay first: most of this file locks the view model as a MenuModel. The rest is
// built-in-list state, kept out of the plugin ABI
typedef struct {
    MenuModel model;
    bool label_scrolls; // The selected label is wider than its row, as of the last draw
    uint8_t animation_frame;
    uint8_t transition; // 0: just moved, 8: settled
    int8_t transition_direction;
} MenuViewModel;
static_assert(
    offsetof(MenuStyle, draw) == 0 && sizeof(MenuStyle) == 8,
    "MenuStyle is the plugin-owned vtable");

struct Menu {
    View* view;
    FuriTimer* scroll_timer;
    FuriTimer* animation_timer;
};

static void menu_draw_callback(Canvas* canvas, void* _model) {
    MenuViewModel* view_model = _model;
    MenuModel* model = &view_model->model;

    canvas_clear(canvas);

    view_model->label_scrolls = false;
    if(model->position >= model->count) {
        canvas_draw_str(canvas, 2, 32, "Empty");
        elements_scrollbar(canvas, 0, 0);
    } else if(model->style) {
        model->style->draw(canvas, model);
    } else {
        const bool compact = canvas_height(canvas) < 60;
        const int32_t row_step = compact ? 17 : 21;
        const int32_t selected_height = compact ? 17 : 20;
        const int32_t shift =
            view_model->transition < 8 ?
                potenz_ui_ease_out(view_model->transition) * view_model->transition_direction * 2 :
                0;

        for(size_t i = 0; i < 3; i++) {
            const MenuItem* item =
                &model->items[(model->position + model->count + i - 1) % model->count];
            const bool selected = (i == 1);
            const int32_t y = i * row_step + shift;
            const int32_t label_width = selected ? 86 : MENU_LABEL_WIDTH;

            canvas_set_color(canvas, ColorBlack);
            if(selected) {
                potenz_ui_draw_focus(
                    canvas, 0, y, 123, selected_height, view_model->animation_frame);
                canvas_set_color(canvas, ColorWhite);
            }

            canvas_set_font(canvas, selected ? FontPrimary : FontSecondary);
            canvas_draw_icon_animation(
                canvas, selected ? 6 : 4, y + (compact ? 1 : 3), item->icon);
            const int32_t text_y = y + (compact ? 12 : 14);
            if(canvas_string_width(canvas, item->label) <= label_width) {
                canvas_draw_str(canvas, selected ? 25 : 22, text_y, item->label);
            } else {
                view_model->label_scrolls |= selected;
                elements_scrollable_text_line_str(
                    canvas,
                    selected ? 25 : 22,
                    text_y,
                    label_width,
                    item->label,
                    // One extra step on the start of the label before it moves
                    (selected && model->scroll_counter > 1) ? model->scroll_counter - 1 : 0,
                    !selected,
                    false);
            }
            canvas_set_color(canvas, ColorBlack);
        }

        elements_scrollbar(canvas, model->position, model->count);
    }
}

static void menu_set_position(MenuViewModel* view_model, size_t position) {
    MenuModel* model = &view_model->model;
    if(position >= model->count || position == model->position) return;
    // A style gets a mutable model, so the old position may have been written since it was checked
    if(model->position < model->count) {
        icon_animation_stop(model->items[model->position].icon);
    }
    const size_t previous = model->position;
    view_model->transition_direction =
        (position == previous + 1 || (position == 0 && previous == model->count - 1)) ? -1 : 1;
    view_model->transition = 0;
    model->position = position;
    model->scroll_counter = 0;
    icon_animation_start(model->items[position].icon);
}

static bool menu_process_move(Menu* menu, InputKey key) {
    bool consumed = false;
    bool dropped = false;
    size_t requested = 0;
    size_t count = 0;
    with_view_model(
        menu->view,
        MenuViewModel * view_model,
        {
            MenuModel* model = &view_model->model;
            if(model->style) {
                consumed = true;
                if(model->position < model->count) {
                    requested = model->style->navigate(model, key);
                    count = model->count;
                    dropped = requested >= count;
                    menu_set_position(view_model, requested);
                }
            } else if(key == InputKeyUp || key == InputKeyDown) {
                consumed = true;
                if(model->position < model->count) {
                    size_t position = model->position;
                    if(key == InputKeyUp) {
                        position = position ? position - 1 : model->count - 1;
                    } else {
                        position = (position + 1) % model->count;
                    }
                    menu_set_position(view_model, position);
                }
            }
        },
        consumed);
    // Dropping this silently is what kept the C64 and Compact dead keys invisible
    if(dropped) {
        FURI_LOG_W(TAG, "Style asked for item %zu of %zu on key %d", requested, count, key);
    }
    return consumed;
}

static void menu_process_ok(Menu* menu) {
    MenuItem* item = NULL;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(model->position < model->count) {
                item = &model->items[model->position];
            }
        },
        true);
    if(item && item->callback) {
        item->callback(item->callback_context, item->index);
    }
}

static bool menu_input_callback(InputEvent* event, void* context) {
    Menu* menu = context;

    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    switch(event->key) {
    case InputKeyOk:
        if(event->type != InputTypeShort) return false;
        menu_process_ok(menu);
        return true;
    case InputKeyUp:
    case InputKeyDown:
    case InputKeyLeft:
    case InputKeyRight:
        return menu_process_move(menu, event->key);
    default:
        return false;
    }
}

static void menu_scroll_timer_callback(void* context) {
    Menu* menu = context;
    bool redraw = false;
    with_view_model(
        menu->view,
        MenuViewModel * view_model,
        {
            if(view_model->model.style || view_model->label_scrolls) {
                view_model->model.scroll_counter++;
                redraw = true;
            }
        },
        redraw);
}

static void menu_animation_timer_callback(void* context) {
    Menu* menu = context;
    bool redraw = false;
    with_view_model(
        menu->view,
        MenuViewModel * view_model,
        {
            view_model->animation_frame++;
            if(!view_model->model.style) {
                if(view_model->transition < 8) view_model->transition++;
                redraw = true;
            }
        },
        redraw);
}

static void menu_enter(void* context) {
    Menu* menu = context;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(model->position < model->count) {
                icon_animation_start(model->items[model->position].icon);
            }
            model->scroll_counter = 0;
        },
        false);
    with_view_model(menu->view, MenuViewModel * model, { model->transition = 8; }, false);
    furi_timer_start(menu->scroll_timer, furi_ms_to_ticks(MENU_SCROLL_INTERVAL_MS));
    furi_timer_start(menu->animation_timer, furi_ms_to_ticks(MENU_FRAME_INTERVAL_MS));
}

static void menu_exit(void* context) {
    Menu* menu = context;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(model->position < model->count) {
                icon_animation_stop(model->items[model->position].icon);
            }
        },
        false);
    furi_timer_stop(menu->scroll_timer);
    furi_timer_stop(menu->animation_timer);
}

Menu* menu_alloc(void) {
    Menu* menu = malloc(sizeof(Menu));
    menu->view = view_alloc();
    view_set_context(menu->view, menu);
    view_allocate_model(menu->view, ViewModelTypeLocking, sizeof(MenuViewModel));
    view_set_draw_callback(menu->view, menu_draw_callback);
    view_set_input_callback(menu->view, menu_input_callback);
    view_set_enter_callback(menu->view, menu_enter);
    view_set_exit_callback(menu->view, menu_exit);
    menu->scroll_timer = furi_timer_alloc(menu_scroll_timer_callback, FuriTimerTypePeriodic, menu);
    menu->animation_timer =
        furi_timer_alloc(menu_animation_timer_callback, FuriTimerTypePeriodic, menu);

    with_view_model(
        menu->view,
        MenuViewModel * model,
        {
            memset(model, 0, sizeof(MenuViewModel));
            model->transition = 8;
        },
        true);

    return menu;
}

void menu_free(Menu* menu) {
    furi_check(menu);

    // Defence in depth: with the timer already gone, menu_reset() below cannot meet a scroll
    // callback parked on the model mutex, whatever it does with the lock
    furi_timer_free(menu->animation_timer);
    furi_timer_free(menu->scroll_timer);
    menu_reset(menu);
    view_free(menu->view);

    free(menu);
}

View* menu_get_view(Menu* menu) {
    furi_check(menu);
    return menu->view;
}

void menu_add_item(
    Menu* menu,
    const char* label,
    const Icon* icon,
    uint32_t index,
    MenuItemCallback callback,
    void* context) {
    furi_check(menu);
    furi_check(label);

    with_view_model(
        menu->view,
        MenuModel * model,
        {
            model->items = realloc(model->items, (model->count + 1) * sizeof(MenuItem));
            MenuItem* item = &model->items[model->count++];
            item->label = label;
            item->icon = icon_animation_alloc(icon ? icon : &A_Plugins_14);
            view_tie_icon_animation(menu->view, item->icon);
            item->index = index;
            item->callback = callback;
            item->callback_context = context;
        },
        true);
}

void menu_reset(Menu* menu) {
    furi_check(menu);

    MenuItem* items = NULL;
    size_t count = 0;
    with_view_model(
        menu->view,
        MenuModel * model,
        {
            items = model->items;
            count = model->count;
            model->items = NULL;
            model->count = 0;
            model->position = 0;
            model->scroll_counter = 0;
            model->offset = 0;
        },
        true);

    // Only after the model has let go of them: icon_animation_free() blocks on the timer daemon,
    // which is where menu_scroll_timer_callback() waits for the model mutex
    for(size_t i = 0; i < count; i++) {
        icon_animation_free(items[i].icon);
    }
    free(items);
}

void menu_set_selected_item(Menu* menu, uint32_t index) {
    furi_check(menu);

    with_view_model(
        menu->view,
        MenuModel * model,
        {
            if(index < model->count) {
                model->position = index;
                model->scroll_counter = 0;
            }
        },
        true);
}

void menu_set_style(Menu* menu, const MenuStyle* style) {
    furi_check(menu);

    with_view_model(
        menu->view,
        MenuModel * model,
        {
            model->style = style;
            model->scroll_counter = 0;
            model->offset = 0;
        },
        true);
}
