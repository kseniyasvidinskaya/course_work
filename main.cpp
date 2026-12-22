#include "structures.h"
#include "services.h"
#include "auth.h"

#include <FL/Fl.H>
#include <FL/Fl_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Float_Input.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Browser.H>
#include <FL/Fl_Check_Browser.H>
#include <FL/Fl_Choice.H>
#include <FL/fl_ask.H>

#include <cstdlib>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

using namespace std;

Fl_Window* login_window = nullptr;
Fl_Window* main_window = nullptr;
Fl_Window* shop_window = nullptr;
Fl_Window* prod_window = nullptr;
Fl_Window* del_window = nullptr;
Fl_Window* filter_window = nullptr;
Fl_Window* sort_window = nullptr;
Fl_Window* second_window = nullptr;
Fl_Window* display_window = nullptr;

Fl_Window* select_prod_window = nullptr;
Fl_Choice* select_prod_choice = nullptr;
Fl_Window* edit_prod_menu_window = nullptr;
Fl_Window* edit_prod_field_window = nullptr;
Fl_Input* edit_prod_field_input = nullptr;
Fl_Check_Browser* edit_prod_shop_check = nullptr;
vector<Shop> edit_shop_list;
Fl_Box* edit_prod_field_label = nullptr;
int current_edit_prod_action = 0;
int current_prod_id = -1;
vector<Product> all_prods;

Fl_Window* select_shop_window = nullptr;
Fl_Choice* select_shop_choice = nullptr;
Fl_Window* edit_shop_menu_window = nullptr;
Fl_Window* edit_shop_field_window = nullptr;
Fl_Input* edit_shop_field_input = nullptr;
Fl_Box* edit_shop_field_label = nullptr;
int current_edit_shop_action = 0;
int current_shop_id = -1;
vector<Shop> all_shops;

Fl_Secret_Input* pass_input = nullptr;
Fl_Input* s_name_in = nullptr;
Fl_Input* s_city_in = nullptr;
Fl_Input* s_street_in = nullptr;
Fl_Input* s_house_in = nullptr;

Fl_Input* p_name_in = nullptr;
Fl_Input* p_vendor_in = nullptr;
Fl_Input* p_date_in = nullptr;
Fl_Input* p_package_in = nullptr;
Fl_Float_Input* p_price_in = nullptr;
Fl_Check_Browser* p_shop_check = nullptr;
vector<Shop> product_shops;

Fl_Input* del_name_in = nullptr;
Fl_Input* del_vendor_in = nullptr;
Fl_Input* del_package_in = nullptr;
Fl_Choice* del_shop_choice = nullptr;
Fl_Browser* del_window_browser = nullptr;
vector<Product> del_products;
vector<Shop> delete_shops;
int del_product_id = -1;

Fl_Choice* filter_field_choice = nullptr;
Fl_Choice* filter_op_choice = nullptr;
Fl_Input* filter_value_in = nullptr;

Fl_Choice* sort_field_choice = nullptr;
Fl_Choice* sort_choice = nullptr;

Fl_Float_Input* second_price_in = nullptr;
Fl_Browser* result_browser = nullptr;

bool confirm_action(const char* message) {
    return fl_choice("%s", "Отмена", "ОК", nullptr, message) == 1;
}

string money(double value) {
    ostringstream out;
    out << fixed << setprecision(2) << value;
    return out.str();
}

void add_shop_to_browser(Fl_Browser* browser, const Shop& shop) {
    browser->add((string(shop.name)).c_str());
    browser->add(("  Адрес: " + string(shop.city) + ", ул. " + string(shop.street) +
                  ", д. " + string(shop.house)).c_str());
    browser->add("---");
}

void add_product_to_browser(Fl_Browser* browser, const Product& product, const vector<Shop>& shops) {
    browser->add((string(product.name)).c_str());
    browser->add(("  Вендор: " + string(product.vendor)).c_str());
    browser->add(("  Дата: " + string(product.date) + " | Цена: " + money(product.price)).c_str());
    browser->add(("  Комплектация: " + string(product.package)).c_str());
    string shop_text = "  Поставщики: ";
    if (product.shopCount == 0) {
        shop_text += "нет";
    } else {
        for (int i = 0; i < product.shopCount; ++i) {
            if (i != 0) shop_text += ", ";
            int id = product.shopIds[i];
            string label;
            for (const Shop& shop : shops) {
                if (shop.id == id) {
                    label = string(shop.name);
                    break;
                }
            }
            if (label.empty()) label = "не найден";
            shop_text += label;
        }
    }
    browser->add(shop_text.c_str());
    browser->add("---");
}

void show_product_list(const vector<Product>& products, const char* title, const char* empty_message) {
    result_browser->clear();
    display_window->copy_label(title);
    if (products.empty()) {
        result_browser->add(empty_message);
    } else {
        string shop_error;
        vector<Shop> shops = get_shops(shop_error);
        if (!shop_error.empty()) {
            result_browser->add(("Внимание: " + shop_error).c_str());
            result_browser->add("");
        }
        for (const Product& product : products) {
            add_product_to_browser(result_browser, product, shops);
        }
    }
    display_window->show();
}

void show_shop_list(const vector<Shop>& shops, const char* title, const char* empty_message) {
    result_browser->clear();
    display_window->copy_label(title);
    if (shops.empty()) {
        result_browser->add(empty_message);
    } else {
        for (const Shop& shop : shops) {
            add_shop_to_browser(result_browser, shop);
        }
    }
    display_window->show();
}

bool load_shops_to_choice(Fl_Choice* choice, vector<Shop>& target, bool include_empty, string& error) {
    choice->clear();
    target = get_shops(error);
    if (include_empty) choice->add("Не выбран");
    if (!error.empty()) {
        if (choice->size() > 0) choice->value(0);
        return false;
    }
    for (const Shop& shop : target) {
        choice->add((string(shop.name)).c_str());
    }
    if (choice->size() > 0) choice->value(0);
    return true;
}

void login_cb(Fl_Widget*, void*) {
    bool first_run = false;
    string error;
    if (check_or_set_password(pass_input->value(), first_run, error)) {
        if (first_run) fl_message("Пароль установлен.");
        login_window->hide();
        main_window->show();
    } else {
        fl_alert("%s", error.c_str());
    }
}

void save_shop_cb(Fl_Widget*, void*) {
    if (!confirm_action("Добавить поставщика?")) return;
    int new_id = 0;
    string error;
    if (add_shop(s_name_in->value(), s_city_in->value(), s_street_in->value(),
                 s_house_in->value(), new_id, error)) {
        shop_window->hide();
        fl_message("Поставщик добавлен.");
    } else {
        fl_alert("%s", error.c_str());
    }
}

void view_shops_cb(Fl_Widget*, void*) {
    string error;
    vector<Shop> shops = get_shops(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    show_shop_list(shops, "Поставщики", "Файл поставщиков пуст.");
}

void open_prod_window_cb(Fl_Widget*, void*) {
    p_name_in->value("");
    p_vendor_in->value("");
    p_date_in->value("");
    p_package_in->value("");
    p_price_in->value("");
    p_shop_check->clear();

    string error;
    product_shops = get_shops(error);
    if (!error.empty()) {
        fl_alert("Список поставщиков недоступен:\n%s", error.c_str());
    }
    for (const Shop& shop : product_shops) {
        p_shop_check->add((string(shop.name) +
                           " | " + string(shop.city)).c_str());
    }
    prod_window->show();
}

void save_prod_cb(Fl_Widget*, void*) {
    if (!confirm_action("Добавить продукт?")) return;

    string selected_ids;
    for (int i = 1; i <= p_shop_check->nitems(); ++i) {
        if (p_shop_check->checked(i) && i - 1 < static_cast<int>(product_shops.size())) {
            selected_ids += to_string(product_shops[i - 1].id) + " ";
        }
    }

    string error;
    if (add_product(p_name_in->value(), p_vendor_in->value(), p_date_in->value(),
                    p_package_in->value(), p_price_in->value(), selected_ids, error)) {
        prod_window->hide();
        fl_message("Продукт добавлен.");
    } else {
        fl_alert("%s", error.c_str());
    }
}

void view_prods_cb(Fl_Widget*, void*) {
    string error;
    vector<Product> products = get_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    show_product_list(products, "Продукты", "Файл продуктов пуст.");
}

void search_cb(Fl_Widget*, void*) {
    const char* input = fl_input("Ключ поиска (название продукта):", "");
    if (!input || string(input).empty()) return;

    string error;
    vector<Product> found = search_products_by_key(input, error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (found.empty()) {
        fl_alert("Не найдено.");
        return;
    }
    show_product_list(found, "Поиск", "Не найдено.");
}

void view_analytics_cb(Fl_Widget*, void*) {
    string error;
    vector<ProductAvailability> analytics = get_analytics(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }

    result_browser->clear();
    display_window->copy_label("Наличие продуктов");
    if (analytics.empty()) {
        result_browser->add("Нет данных.");
    } else {
        for (const ProductAvailability& item : analytics) {
            result_browser->add(("Продукт: " + item.product_name).c_str());
            if (item.shop_lines.empty()) {
                result_browser->add("   -> Нет в наличии");
            } else {
                for (const string& line : item.shop_lines) {
                    result_browser->add(line.c_str());
                }
            }
            result_browser->add("");
        }
    }
    display_window->show();
}

void open_select_prod_cb(Fl_Widget*, void*) {
    string error;
    all_prods = get_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (all_prods.empty()) {
        fl_alert("Файл продуктов пуст.");
        return;
    }

    select_prod_choice->clear();
    for (const Product& product : all_prods) {
        select_prod_choice->add((string(product.name)).c_str());
    }
    select_prod_choice->value(0);
    select_prod_window->show();
}

void select_prod_next_cb(Fl_Widget*, void*) {
    int index = select_prod_choice->value();
    if (index < 0 || index >= static_cast<int>(all_prods.size())) return;
    current_prod_id = all_prods[index].id;
    select_prod_window->hide();
    edit_prod_menu_window->show();
}

void edit_prod_field_cb(Fl_Widget*, void* data) {
    current_edit_prod_action = static_cast<int>(reinterpret_cast<size_t>(data));
    string error;
    Product product{};
    bool found = false;
    if (!find_product_by_id(current_prod_id, product, found, error)) { fl_alert("%s", error.c_str()); return; }
    if (!found) { fl_alert("Продукт не найден."); return; }
    
    string current_value; string label_text; int max_size = 149;
    if (current_edit_prod_action == 1) { current_value = product.name; label_text = "Текущее название: "; max_size = 149; }
    else if (current_edit_prod_action == 2) { current_value = product.vendor; label_text = "Текущий вендор: "; max_size = 99; }
    else if (current_edit_prod_action == 3) { current_value = product.date; label_text = "Текущая дата: "; max_size = 10; }
    else if (current_edit_prod_action == 4) { current_value = product.package; label_text = "Текущий комплект: "; max_size = 59; }
    else if (current_edit_prod_action == 5) { current_value = money(product.price) + " руб."; label_text = "Текущая цена: "; max_size = 32; }
    
    edit_prod_field_label->copy_label((label_text + current_value).c_str());
    
    if (current_edit_prod_action == 6) {
        edit_prod_field_label->copy_label("Отметьте галочками нужных поставщиков:");
        edit_prod_field_input->hide();
        
        string err;
        edit_shop_list = get_shops(err);
        edit_prod_shop_check->clear();
        for (const Shop& shop : edit_shop_list) {
            edit_prod_shop_check->add(string(shop.name).c_str());
        }
        for (int i = 1; i <= edit_prod_shop_check->nitems(); ++i) {
            edit_prod_shop_check->checked(i, false);
            for (int j = 0; j < product.shopCount; ++j) {
                if (edit_shop_list[i-1].id == product.shopIds[j]) {
                    edit_prod_shop_check->checked(i, true);
                }
            }
        }
        edit_prod_shop_check->show();
    } else {
        edit_prod_field_input->maximum_size(max_size); 
        edit_prod_field_input->value(""); 
        edit_prod_field_input->show();
        edit_prod_shop_check->hide();
    }
    edit_prod_field_window->show();
}



void save_edit_prod_field_cb(Fl_Widget*, void*) {
    if (!confirm_action("Сохранить изменения продукта?")) return;
    string value = edit_prod_field_input->value();
    if (current_edit_prod_action != 6 && value.empty()) {
        fl_alert("Поле не может быть пустым.");
        return;
    }

    string error;
    bool ok = false;
    string success;

    if (current_edit_prod_action == 1) {
        ok = edit_product_fields(current_prod_id, value, "", "", "", "", "", error);
        success = "Название обновлено.";
    } else if (current_edit_prod_action == 2) {
        ok = edit_product_fields(current_prod_id, "", value, "", "", "", "", error);
        success = "Вендор обновлён.";
    } else if (current_edit_prod_action == 3) {
        ok = edit_product_fields(current_prod_id, "", "", value, "", "", "", error);
        success = "Дата обновлена.";
    } else if (current_edit_prod_action == 4) {
        ok = edit_product_fields(current_prod_id, "", "", "", value, "", "", error);
        success = "Комплектация обновлена.";
    } else if (current_edit_prod_action == 5) {
        ok = edit_product_fields(current_prod_id, "", "", "", "", value, "", error);
        success = "Цена обновлена.";
    } else if (current_edit_prod_action == 6) {
        string selected_ids = "";
        for (int i = 1; i <= edit_prod_shop_check->nitems(); ++i) {
            if (edit_prod_shop_check->checked(i)) {
                selected_ids += to_string(edit_shop_list[i-1].id) + " ";
            }
        }
        if (selected_ids.empty()) selected_ids = "0"; 
        ok = edit_product_fields(current_prod_id, "", "", "", "", "", selected_ids, error);
        success = "Список поставщиков обновлён.";
    }

    if (ok) {
        fl_message("%s", success.c_str());
        edit_prod_field_window->hide();
    } else {
        fl_alert("%s", error.c_str());
    }
}

void open_select_shop_cb(Fl_Widget*, void*) {
    string error;
    all_shops = get_shops(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (all_shops.empty()) {
        fl_alert("Файл поставщиков пуст.");
        return;
    }

    select_shop_choice->clear();
    for (const Shop& shop : all_shops) {
        select_shop_choice->add((string(shop.name)).c_str());
    }
    select_shop_choice->value(0);
    select_shop_window->show();
}


void select_shop_next_cb(Fl_Widget*, void*) {
    int index = select_shop_choice->value();
    if (index < 0 || index >= static_cast<int>(all_shops.size())) return;
    current_shop_id = all_shops[index].id;
    select_shop_window->hide();
    edit_shop_menu_window->show();
}

void edit_shop_field_cb(Fl_Widget*, void* data) {
    current_edit_shop_action = static_cast<int>(reinterpret_cast<size_t>(data));
    string error;
    Shop shop{};
    bool found = false;
    if (!find_shop_by_id(current_shop_id, shop, found, error)) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (!found) {
        fl_alert("Поставщик не найден.");
        return;
    }

    string current_value;
    string label_text;
    int max_size = 99;
    if (current_edit_shop_action == 1) {
        current_value = shop.name;
        label_text = "Текущее имя: ";
        max_size = 99;
    } else if (current_edit_shop_action == 2) {
        current_value = shop.city;
        label_text = "Текущий город: ";
        max_size = 49;
    } else if (current_edit_shop_action == 3) {
        current_value = shop.street;
        label_text = "Текущая улица: ";
        max_size = 99;
    } else if (current_edit_shop_action == 4) {
        current_value = shop.house;
        label_text = "Текущий дом: ";
        max_size = 19;
    }

    edit_shop_field_label->copy_label((label_text + current_value).c_str());
    edit_shop_field_input->maximum_size(max_size);
    edit_shop_field_input->value("");
    edit_shop_field_window->show();
}

void save_edit_shop_field_cb(Fl_Widget*, void*) {
    if (!confirm_action("Сохранить изменения поставщика?")) return;
    string value = edit_shop_field_input->value();
    if (value.empty()) {
        fl_alert("Поле не может быть пустым.");
        return;
    }

    string error;
    bool ok = false;
    string success;

    if (current_edit_shop_action == 1) {
        ok = edit_shop_fields(current_shop_id, value, "", "", "", error);
        success = "Имя обновлено.";
    } else if (current_edit_shop_action == 2) {
        ok = edit_shop_fields(current_shop_id, "", value, "", "", error);
        success = "Город обновлён.";
    } else if (current_edit_shop_action == 3) {
        ok = edit_shop_fields(current_shop_id, "", "", value, "", error);
        success = "Улица обновлена.";
    } else if (current_edit_shop_action == 4) {
        ok = edit_shop_fields(current_shop_id, "", "", "", value, error);
        success = "Дом обновлён.";
    }

    if (ok) {
        fl_message("%s", success.c_str());
        edit_shop_field_window->hide();
    } else {
        fl_alert("%s", error.c_str());
    }
}

void del_browser_cb(Fl_Widget*, void*) {
    int line = del_window_browser->value();
    if (line < 1 || line > static_cast<int>(del_products.size())) return;
    const Product& product = del_products[line - 1];
    del_product_id = product.id;
    del_name_in->value(product.name);
    del_vendor_in->value(product.vendor);
    del_package_in->value(product.package);
}

void open_del_window_cb(Fl_Widget*, void*) {
    string error;
    del_products = get_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (del_products.empty()) {
        fl_alert("Файл продуктов пуст.");
        return;
    }

    del_window_browser->clear();
    for (const Product& product : del_products) {
        del_window_browser->add((string(product.name) +
                                 " | " + string(product.vendor) + " | " +
                                 string(product.package)).c_str());
    }

    del_product_id = -1;
    del_name_in->value("");
    del_vendor_in->value("");
    del_package_in->value("");

    string shop_error;
    if (!load_shops_to_choice(del_shop_choice, delete_shops, true, shop_error)) {
        fl_alert("Список поставщиков недоступен:\n%s", shop_error.c_str());
    }
    del_window->show();
}

void save_del_cb(Fl_Widget*, void*) {
    if (del_product_id < 0) {
        fl_alert("Выберите продукт в списке.");
        return;
    }

    int shop_id = 0;
    int index = del_shop_choice->value();
    if (index > 0 && index - 1 < static_cast<int>(delete_shops.size())) {
        shop_id = delete_shops[index - 1].id;
    }

    const char* question = (shop_id == 0)
        ? "Удалить продукт полностью?"
        : "Удалить продукт только у выбранного поставщика?";
    if (!confirm_action(question)) return;

    string error;
    if (delete_product(del_product_id, shop_id, error)) {
        del_window->hide();
        fl_message("Удаление выполнено.");
    } else {
        fl_alert("%s", error.c_str());
    }
}

void save_filter_cb(Fl_Widget*, void*) {
    if (!confirm_action("Применить фильтр?")) return;

    string error;
    vector<Product> products = get_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (products.empty()) {
        fl_alert("Файл продуктов пуст.");
        return;
    }

    SortField field = static_cast<SortField>(filter_field_choice->value());
    FilterOp op = static_cast<FilterOp>(filter_op_choice->value());
    vector<Product> result;
    if (!filter_products(products, field, op, filter_value_in->value(), result, error)) {
        fl_alert("%s", error.c_str());
        return;
    }

    filter_window->hide();
    show_product_list(result, "Фильтрация", "Нет записей, удовлетворяющих условию.");
}

void save_sort_cb(Fl_Widget*, void*) {
    string error;
    vector<Product> products = get_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    if (products.empty()) {
        fl_alert("Файл продуктов пуст.");
        return;
    }

    SortField field = static_cast<SortField>(sort_field_choice->value());
    bool ascending = (sort_choice->value() == 0);
    vector<Product> result;
    if (!sort_products_by_field(products, field, ascending, result, error)) {
        fl_alert("%s", error.c_str());
        return;
    }

    sort_window->hide();
    show_product_list(result, "Сортировка", "Файл продуктов пуст.");
}

void form_second_cb(Fl_Widget*, void*) {
    if (!confirm_action("Сформировать второй файл?")) return;

    int count = 0;
    string error;
    if (form_second_file(second_price_in->value(), count, error)) {
        second_window->hide();
        fl_message("Второй файл сформирован. Записей: %d.", count);
    } else {
        fl_alert("%s", error.c_str());
    }
}

void view_second_cb(Fl_Widget*, void*) {
    string error;
    vector<Product> products = get_filtered_products(error);
    if (!error.empty()) {
        fl_alert("%s", error.c_str());
        return;
    }
    show_product_list(products, "Отбор по цене", "Файл пуст.");
}

void quit_cb(Fl_Widget*, void*) {
    if (!confirm_action("Завершить работу?")) return;

    Fl_Window* windows[] = {
        login_window, main_window, shop_window, prod_window, del_window,
        filter_window, sort_window, second_window, display_window,
        select_prod_window, edit_prod_menu_window, edit_prod_field_window,
        select_shop_window, edit_shop_menu_window, edit_shop_field_window
    };
    for (Fl_Window* window : windows) {
        if (window) window->hide();
    }
    Fl::flush();
    std::exit(0);
}

void build_login_window() {
    login_window = new Fl_Window(420, 230, PROGRAM_NAME);
    login_window->begin();

    Fl_Box* title = new Fl_Box(20, 24, 380, 30, PROGRAM_NAME);
    title->labelfont(FL_BOLD);
    title->labelsize(18);

    Fl_Box* hint = new Fl_Box(20, 66, 380, 24,
        "Введите пароль. При первом запуске пароль будет установлен.");
    hint->labelsize(11);

    pass_input = new Fl_Secret_Input(60, 108, 300, 32, "Пароль:");
    pass_input->when(FL_WHEN_ENTER_KEY);
    pass_input->callback(login_cb);

    Fl_Button* login_button = new Fl_Button(150, 164, 120, 34, "Войти");
    login_button->callback(login_cb);

    login_window->end();
    login_window->callback([](Fl_Widget*, void*) { std::exit(0); });
}

void build_main_window() {
    main_window = new Fl_Window(520, 470, PROGRAM_NAME);
    main_window->begin();

    Fl_Box* header = new Fl_Box(20, 12, 480, 28, PROGRAM_NAME);
    header->labelfont(FL_BOLD);
    header->labelsize(17);

    int y = 52;

    Fl_Box* shop_label = new Fl_Box(20, y, 200, 22, "Поставщики");
    shop_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    shop_label->labelfont(FL_BOLD);
    y += 24;
    Fl_Button* add_shop_button = new Fl_Button(20, y, 150, 30, "Добавить");
    add_shop_button->callback([](Fl_Widget*, void*) { shop_window->show(); });
    Fl_Button* view_shop_button = new Fl_Button(180, y, 150, 30, "Просмотреть");
    view_shop_button->callback(view_shops_cb);
    Fl_Button* edit_shop_button = new Fl_Button(340, y, 150, 30, "Изменить");
    edit_shop_button->callback(open_select_shop_cb);
    y += 40;

    Fl_Box* prod_label = new Fl_Box(20, y, 200, 22, "Продукты");
    prod_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    prod_label->labelfont(FL_BOLD);
    y += 24;
    Fl_Button* add_prod_button = new Fl_Button(20, y, 150, 30, "Добавить");
    add_prod_button->callback(open_prod_window_cb);
    Fl_Button* view_prod_button = new Fl_Button(180, y, 150, 30, "Просмотреть");
    view_prod_button->callback(view_prods_cb);
    Fl_Button* edit_prod_button = new Fl_Button(340, y, 150, 30, "Изменить");
    edit_prod_button->callback(open_select_prod_cb);
    y += 40;
    Fl_Button* delete_prod_button = new Fl_Button(20, y, 150, 30, "Удалить");
    delete_prod_button->callback(open_del_window_cb);
    Fl_Button* search_button = new Fl_Button(180, y, 150, 30, "Поиск");
    search_button->callback(search_cb);
    Fl_Button* analytics_button = new Fl_Button(340, y, 150, 30, "Наличие");
    analytics_button->callback(view_analytics_cb);
    y += 40;

    Fl_Box* second_label = new Fl_Box(20, y, 300, 22, "Отбор по цене");
    second_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    second_label->labelfont(FL_BOLD);
    y += 24;
    Fl_Button* form_second_button = new Fl_Button(20, y, 150, 30, "Сформировать");
    form_second_button->callback([](Fl_Widget*, void*) { second_window->show(); });
    Fl_Button* view_second_button = new Fl_Button(180, y, 150, 30, "Просмотреть");
    view_second_button->callback(view_second_cb);
    y += 40;

    Fl_Box* query_label = new Fl_Box(20, y, 300, 22, "Обработка данных");
    query_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    query_label->labelfont(FL_BOLD);
    y += 24;
    Fl_Button* filter_button = new Fl_Button(20, y, 150, 30, "Фильтрация");
    filter_button->callback([](Fl_Widget*, void*) { filter_window->show(); });
    Fl_Button* sort_button = new Fl_Button(180, y, 150, 30, "Сортировка");
    sort_button->callback([](Fl_Widget*, void*) { sort_window->show(); });
    Fl_Button* quit_button = new Fl_Button(340, y, 150, 30, "Выход");
    quit_button->color(FL_RED);
    quit_button->labelcolor(FL_WHITE);
    quit_button->callback(quit_cb);

    main_window->end();
    main_window->callback(quit_cb);
}

void build_shop_window() {
    shop_window = new Fl_Window(420, 330, "Добавление поставщика");
    shop_window->begin();

    s_name_in = new Fl_Input(150, 25, 240, 30, "Название:");
    s_city_in = new Fl_Input(150, 70, 240, 30, "Город:");
    s_street_in = new Fl_Input(150, 115, 240, 30, "Улица:");
    s_house_in = new Fl_Input(150, 160, 240, 30, "Дом/офис:");

    Fl_Button* save_button = new Fl_Button(95, 240, 100, 32, "Сохранить");
    save_button->callback(save_shop_cb);
    Fl_Button* cancel_button = new Fl_Button(225, 240, 100, 32, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { shop_window->hide(); });

    shop_window->end();
    shop_window->callback([](Fl_Widget*, void*) { shop_window->hide(); });
}

void build_prod_window() {
    prod_window = new Fl_Window(520, 620, "Добавление продукта");
    prod_window->begin();

    p_name_in = new Fl_Input(170, 25, 320, 30, "Название:");
    p_vendor_in = new Fl_Input(170, 70, 320, 30, "Вендор:");
    p_date_in = new Fl_Input(170, 115, 140, 30, "Дата (ДД.ММ.ГГГГ):");
    p_package_in = new Fl_Input(170, 160, 320, 30, "Комплектация:");
    p_price_in = new Fl_Float_Input(170, 205, 140, 30, "Цена:");

    Fl_Box* shops_label = new Fl_Box(20, 250, 320, 22, "Поставщики (можно выбрать несколько):");
    shops_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);
    p_shop_check = new Fl_Check_Browser(20, 275, 480, 240);

    Fl_Button* save_button = new Fl_Button(130, 540, 110, 34, "Сохранить");
    save_button->callback(save_prod_cb);
    Fl_Button* cancel_button = new Fl_Button(280, 540, 110, 34, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { prod_window->hide(); });

    prod_window->end();
    prod_window->callback([](Fl_Widget*, void*) { prod_window->hide(); });
}

void build_del_window() {
    del_window = new Fl_Window(620, 480, "Удаление продукта");
    del_window->begin();

    del_window_browser = new Fl_Browser(20, 20, 580, 250);
    del_window_browser->type(FL_HOLD_BROWSER);
    del_window_browser->callback(del_browser_cb);

    del_name_in = new Fl_Input(130, 285, 470, 28, "Название:");
    del_name_in->deactivate();
    del_vendor_in = new Fl_Input(130, 320, 470, 28, "Вендор:");
    del_vendor_in->deactivate();
    del_package_in = new Fl_Input(130, 355, 470, 28, "Комплект:");
    del_package_in->deactivate();

    del_shop_choice = new Fl_Choice(240, 392, 200, 28, "Только у поставщиков:");
    del_shop_choice->add("Не выбран");

    Fl_Button* delete_button = new Fl_Button(150, 432, 110, 32, "Удалить");
    delete_button->callback(save_del_cb);
    Fl_Button* cancel_button = new Fl_Button(330, 432, 110, 32, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { del_window->hide(); });

    del_window->end();
    del_window->callback([](Fl_Widget*, void*) { del_window->hide(); });
}

void build_filter_window() {
    filter_window = new Fl_Window(460, 250, "Фильтрация продуктов");
    filter_window->begin();

    filter_field_choice = new Fl_Choice(170, 30, 250, 30, "Поле:");
    filter_field_choice->add("Название");
    filter_field_choice->add("Вендор");
    filter_field_choice->add("Дата");
    filter_field_choice->add("Цена");
    filter_field_choice->add("Комплектация");
    filter_field_choice->add("Число поставщиков");
    filter_field_choice->value(0);

    filter_op_choice = new Fl_Choice(170, 75, 250, 30, "Условие:");
    filter_op_choice->add("Содержит");
    filter_op_choice->add("Равно");
    filter_op_choice->add("Не больше");
    filter_op_choice->add("Не меньше");
    filter_op_choice->value(0);

    filter_value_in = new Fl_Input(170, 120, 250, 30, "Значение:");

    Fl_Button* apply_button = new Fl_Button(115, 180, 100, 32, "Применить");
    apply_button->callback(save_filter_cb);
    Fl_Button* cancel_button = new Fl_Button(245, 180, 100, 32, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { filter_window->hide(); });

    filter_window->end();
    filter_window->callback([](Fl_Widget*, void*) { filter_window->hide(); });
}

void build_sort_window() {
    sort_window = new Fl_Window(460, 210, "Сортировка продуктов");
    sort_window->begin();

    sort_field_choice = new Fl_Choice(170, 30, 250, 30, "Поле:");
    sort_field_choice->add("Название");
    sort_field_choice->add("Вендор");
    sort_field_choice->add("Дата");
    sort_field_choice->add("Цена");
    sort_field_choice->add("Комплектация");
    sort_field_choice->add("Число поставщиков");
    sort_field_choice->value(0);

    sort_choice = new Fl_Choice(170, 75, 250, 30, "Порядок:");
    sort_choice->add("По возрастанию");
    sort_choice->add("По убыванию");
    sort_choice->value(0);

    Fl_Button* apply_button = new Fl_Button(115, 140, 100, 32, "Сортировать");
    apply_button->callback(save_sort_cb);
    Fl_Button* cancel_button = new Fl_Button(245, 140, 100, 32, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { sort_window->hide(); });

    sort_window->end();
    sort_window->callback([](Fl_Widget*, void*) { sort_window->hide(); });
}

void build_second_window() {
    second_window = new Fl_Window(460, 190, "Формирование второго файла");
    second_window->begin();

    Fl_Box* hint = new Fl_Box(20, 25, 420, 24,
        "Второй файл: продукты с ценой не выше заданной.");
    hint->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE);

    second_price_in = new Fl_Float_Input(220, 65, 200, 30, "Максимальная цена:");

    Fl_Button* form_button = new Fl_Button(100, 125, 130, 32, "Сформировать");
    form_button->callback(form_second_cb);
    Fl_Button* cancel_button = new Fl_Button(245, 125, 100, 32, "Отмена");
    cancel_button->callback([](Fl_Widget*, void*) { second_window->hide(); });

    second_window->end();
    second_window->callback([](Fl_Widget*, void*) { second_window->hide(); });
}

void build_display_window() {
    display_window = new Fl_Window(700, 520, "Просмотр");
    display_window->begin();
    result_browser = new Fl_Browser(15, 15, 670, 460);
    Fl_Button* close_button = new Fl_Button(295, 482, 110, 28, "Закрыть");
    close_button->callback([](Fl_Widget*, void*) { display_window->hide(); });
    display_window->end();
    display_window->callback([](Fl_Widget*, void*) { display_window->hide(); });
}

void build_edit_prod_windows() {
    select_prod_window = new Fl_Window(720, 180, "Выбор продукта");
    select_prod_window->begin();
    select_prod_choice = new Fl_Choice(100, 45, 570, 30, "Продукт:");
    Fl_Button* next_button = new Fl_Button(150, 110, 100, 32, "Далее");
    next_button->callback(select_prod_next_cb);
    Fl_Button* cancel_select_button = new Fl_Button(280, 110, 100, 32, "Отмена");
    cancel_select_button->callback([](Fl_Widget*, void*) { select_prod_window->hide(); });
    select_prod_window->end();
    select_prod_window->callback([](Fl_Widget*, void*) { select_prod_window->hide(); });

    edit_prod_menu_window = new Fl_Window(420, 320, "Изменение продукта");
    edit_prod_menu_window->begin();
    const char* prod_items[] = {"Название", "Вендор", "Дата", "Комплектация", "Цена", "Поставщики"};
    for (int i = 0; i < 6; ++i) {
        Fl_Button* button = new Fl_Button(110, 25 + i * 40, 200, 30, prod_items[i]);
        button->callback(edit_prod_field_cb,
                         reinterpret_cast<void*>(static_cast<size_t>(i + 1)));
    }
    Fl_Button* back_button = new Fl_Button(110, 270, 200, 30, "Назад");
    back_button->callback([](Fl_Widget*, void*) {
        edit_prod_menu_window->hide();
        select_prod_window->show();
    });
    edit_prod_menu_window->end();
    edit_prod_menu_window->callback([](Fl_Widget*, void*) { edit_prod_menu_window->hide(); });

    edit_prod_field_window = new Fl_Window(560, 350, "Изменение поля");
    edit_prod_field_window->begin();
    edit_prod_field_label = new Fl_Box(20, 20, 520, 40, "");
    edit_prod_field_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    edit_prod_field_input = new Fl_Input(20, 75, 520, 30, "");
    edit_prod_shop_check = new Fl_Check_Browser(20, 75, 520, 200);
    edit_prod_shop_check->hide();
    Fl_Button* save_button = new Fl_Button(160, 290, 110, 32, "Сохранить");
    save_button->callback(save_edit_prod_field_cb);
    Fl_Button* cancel_field_button = new Fl_Button(300, 290, 110, 32, "Отмена");
    cancel_field_button->callback([](Fl_Widget*, void*) { edit_prod_field_window->hide(); });
    edit_prod_field_window->end();
    edit_prod_field_window->callback([](Fl_Widget*, void*) { edit_prod_field_window->hide(); });
}

void build_edit_shop_windows() {
    select_shop_window = new Fl_Window(700, 180, "Выбор поставщика");
    select_shop_window->begin();
    select_shop_choice = new Fl_Choice(100, 45, 570, 30, "Поставщик:");
    Fl_Button* next_button = new Fl_Button(150, 110, 100, 32, "Далее");
    next_button->callback(select_shop_next_cb);
    Fl_Button* cancel_select_button = new Fl_Button(280, 110, 100, 32, "Отмена");
    cancel_select_button->callback([](Fl_Widget*, void*) { select_shop_window->hide(); });
    select_shop_window->end();
    select_shop_window->callback([](Fl_Widget*, void*) { select_shop_window->hide(); });

    edit_shop_menu_window = new Fl_Window(420, 270, "Изменение поставщика");
    edit_shop_menu_window->begin();
    const char* shop_items[] = {"Название", "Город", "Улица", "Дом/офис"};
    for (int i = 0; i < 4; ++i) {
        Fl_Button* button = new Fl_Button(110, 25 + i * 40, 200, 30, shop_items[i]);
        button->callback(edit_shop_field_cb,
                         reinterpret_cast<void*>(static_cast<size_t>(i + 1)));
    }
    Fl_Button* back_button = new Fl_Button(110, 200, 200, 30, "Назад");
    back_button->callback([](Fl_Widget*, void*) {
        edit_shop_menu_window->hide();
        select_shop_window->show();
    });
    edit_shop_menu_window->end();
    edit_shop_menu_window->callback([](Fl_Widget*, void*) { edit_shop_menu_window->hide(); });

    edit_shop_field_window = new Fl_Window(560, 190, "Изменение поля");
    edit_shop_field_window->begin();
    edit_shop_field_label = new Fl_Box(20, 20, 520, 40, "");
    edit_shop_field_label->align(FL_ALIGN_LEFT | FL_ALIGN_INSIDE | FL_ALIGN_WRAP);
    edit_shop_field_input = new Fl_Input(20, 75, 520, 30, "");
    Fl_Button* save_button = new Fl_Button(160, 130, 110, 32, "Сохранить");
    save_button->callback(save_edit_shop_field_cb);
    Fl_Button* cancel_field_button = new Fl_Button(300, 130, 110, 32, "Отмена");
    cancel_field_button->callback([](Fl_Widget*, void*) { edit_shop_field_window->hide(); });
    edit_shop_field_window->end();
    edit_shop_field_window->callback([](Fl_Widget*, void*) { edit_shop_field_window->hide(); });
}

int main(int argc, char** argv) {
    string error;
    if (!ensure_files_migrated(error)) {
        fl_alert("Не удалось подготовить файлы данных:\n%s", error.c_str());
        return 1;
    }

    build_login_window();
    build_main_window();
    build_shop_window();
    build_prod_window();
    build_del_window();
    build_filter_window();
    build_sort_window();
    build_second_window();
    build_display_window();
    build_edit_prod_windows();
    build_edit_shop_windows();

    login_window->show(argc, argv);
    return Fl::run();
}
