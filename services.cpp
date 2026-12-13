#include "services.h"
#include "auth.h"

#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
using namespace std;

namespace {

struct RecordFileHeader {
    char magic[4];
    uint32_t version;
    uint32_t record_size;
    uint32_t reserved;
    uint64_t record_count;
};
static_assert(sizeof(RecordFileHeader) == 24, "RecordFileHeader must be 24 bytes");

const char MAGIC_SHOPS[4] = {'S', 'H', 'P', '1'};
const char MAGIC_PRODUCTS[4] = {'P', 'R', 'D', '1'};
const char MAGIC_SECOND[4] = {'F', 'L', 'T', '1'};

struct LegacyProduct {
    char name[150];
    char vendor[100];
    char date[12];
    char package[60];
    double price;
    int shopIds[10];
    int shopCount;
    bool isDeleted;
};

string cstr(const char* s, size_t maxLen) {
    size_t n = 0;
    while (n < maxLen && s[n] != '\0') ++n;
    return string(s, n);
}

void copy_to_char_array(char* dest, const string& src, size_t max_len) {
    if (!dest || max_len == 0) return;
    memset(dest, 0, max_len);
    size_t n = min(src.size(), max_len - 1);
    memcpy(dest, src.data(), n);
    dest[n] = '\0';
}

bool is_leap(int year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

bool is_valid_date(const string& s) {
    if (s.size() != 10 || s[2] != '.' || s[5] != '.') return false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (i != 2 && i != 5 && !isdigit(static_cast<unsigned char>(s[i]))) return false;
    }
    int day = stoi(s.substr(0, 2));
    int month = stoi(s.substr(3, 2));
    int year = stoi(s.substr(6, 4));
    if (year < 1900 || year > 2100 || month < 1 || month > 12 || day < 1) return false;
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int max_day = days[month - 1] + ((month == 2 && is_leap(year)) ? 1 : 0);
    return day <= max_day;
}

int date_key(const string& s) {
    if (!is_valid_date(s)) return 0;
    int day = stoi(s.substr(0, 2));
    int month = stoi(s.substr(3, 2));
    int year = stoi(s.substr(6, 4));
    return year * 10000 + month * 100 + day;
}

bool parse_int_strict(const string& text, int& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    long value = strtol(text.c_str(), &end, 10);
    if (errno == ERANGE || end == text.c_str()) return false;
    while (*end != '\0' && isspace(static_cast<unsigned char>(*end))) ++end;
    if (*end != '\0') return false;
    if (value < numeric_limits<int>::min() || value > numeric_limits<int>::max()) return false;
    out = static_cast<int>(value);
    return true;
}

bool parse_double_strict(const string& text, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    errno = 0;
    double value = strtod(text.c_str(), &end);
    if (end == text.c_str() || errno == ERANGE || !isfinite(value)) return false;
    while (*end != '\0' && isspace(static_cast<unsigned char>(*end))) ++end;
    if (*end != '\0') return false;
    out = value;
    return true;
}

bool get_file_size(const string& path, bool& exists, uint64_t& size, string& error) {
    error.clear();
    error_code ec;
    exists = fs::exists(path, ec);
    if (ec) { error = "Не удалось проверить файл " + path + "."; return false; }
    if (!exists) { size = 0; return true; }
    if (!fs::is_regular_file(path, ec) || ec) { error = "Файл " + path + " не является обычным файлом."; return false; }
    uintmax_t raw_size = fs::file_size(path, ec);
    if (ec) { error = "Не удалось получить размер файла " + path + "."; return false; }
    size = static_cast<uint64_t>(raw_size);
    return true;
}

void remove_file(const string& path) { error_code ec; fs::remove(path, ec); }

bool read_access_denied(const string& path) {
#ifdef _WIN32
    HANDLE handle = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        DWORD code = GetLastError();
        return code == ERROR_ACCESS_DENIED || code == ERROR_SHARING_VIOLATION;
    }
    CloseHandle(handle); return false;
#else
    return access(path.c_str(), R_OK) != 0 && errno == EACCES;
#endif
}

string read_open_error(const string& path) {
    if (read_access_denied(path)) return "Нет доступа к файлу " + path + ".";
    return "Не удалось открыть файл " + path + ".";
}

bool replace_file(const string& tmp, const string& target, string& error) {
#ifdef _WIN32
    if (!MoveFileExA(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { error = "Не удалось заменить файл " + target + "."; return false; }
    return true;
#else
    error_code ec; fs::rename(tmp, target, ec);
    if (ec) { error = "Не удалось заменить файл " + target + "."; return false; }
    return true;
#endif
}

bool read_header(ifstream& in, const string& path, const char magic[4], uint32_t record_size, uint64_t& count, string& error) {
    RecordFileHeader header{};
    if (!in.read(reinterpret_cast<char*>(&header), sizeof(header))) { error = "Не удалось прочитать заголовок файла " + path + "."; return false; }
    if (memcmp(header.magic, magic, 4) != 0) { error = "Нарушен формат файла " + path + "."; return false; }
    if (header.version != 1 || header.record_size != record_size) { error = "Неподдерживаемая версия формата файла " + path + "."; return false; }
    count = header.record_count; return true;
}

bool write_header(ofstream& out, const string& path, const char magic[4], uint32_t record_size, uint64_t count, string& error) {
    RecordFileHeader header{};
    memcpy(header.magic, magic, 4);
    header.version = 1; header.record_size = record_size; header.reserved = 0; header.record_count = count;
    out.write(reinterpret_cast<const char*>(&header), sizeof(header));
    if (!out) { error = "Ошибка записи заголовка файла " + path + "."; return false; }
    return true;
}

void normalize_record(Shop& s) {
    s.name[sizeof(s.name) - 1] = '\0'; s.city[sizeof(s.city) - 1] = '\0'; s.street[sizeof(s.street) - 1] = '\0'; s.house[sizeof(s.house) - 1] = '\0';
}

void normalize_record(Product& p) {
    p.name[sizeof(p.name) - 1] = '\0'; p.vendor[sizeof(p.vendor) - 1] = '\0'; p.date[sizeof(p.date) - 1] = '\0'; p.package[sizeof(p.package) - 1] = '\0';
    if (p.shopCount < 0) p.shopCount = 0;
    if (p.shopCount > MAX_SHOPS_PER_PRODUCT) p.shopCount = MAX_SHOPS_PER_PRODUCT;
}

template <typename T> bool validate_file(const string& path, const char magic[4], bool& exists, uint64_t& count, string& error) {
    count = 0; uint64_t size = 0;
    if (!get_file_size(path, exists, size, error)) return false;
    if (!exists || size == 0) return true;
    if (size < sizeof(RecordFileHeader)) { error = "Нарушен формат файла " + path + "."; return false; }
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    uint64_t header_count = 0;
    if (!read_header(in, path, magic, static_cast<uint32_t>(sizeof(T)), header_count, error)) return false;
    if (header_count > (size - sizeof(RecordFileHeader)) / sizeof(T) || sizeof(RecordFileHeader) + header_count * sizeof(T) != size) { error = "Нарушен формат файла " + path + "."; return false; }
    count = header_count; return true;
}

template <typename T> bool read_records(const string& path, const char magic[4], bool allow_missing, vector<T>& out, string& error) {
    out.clear(); bool exists = false; uint64_t count = 0;
    if (!validate_file<T>(path, magic, exists, count, error)) return false;
    if (!exists) { if (!allow_missing) error = "Файл " + path + " не найден."; return allow_missing; }
    if (count == 0) return true;
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));
    if (!in) { error = "Ошибка чтения файла " + path + "."; return false; }
    for (uint64_t i = 0; i < count; ++i) {
        T record{};
        if (!in.read(reinterpret_cast<char*>(&record), sizeof(T))) { error = "Ошибка чтения файла " + path + "."; out.clear(); return false; }
        normalize_record(record); out.push_back(record);
    }
    if (in.bad()) { error = "Ошибка чтения файла " + path + "."; out.clear(); return false; }
    return true;
}

template <typename T> bool max_id(const string& path, const char magic[4], int T::*member, int& maxId, string& error) {
    maxId = 0; bool exists = false; uint64_t count = 0;
    if (!validate_file<T>(path, magic, exists, count, error)) return false;
    if (!exists || count == 0) return true;
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));
    if (!in) { error = "Ошибка чтения файла " + path + "."; return false; }
    for (uint64_t i = 0; i < count; ++i) {
        T record{};
        if (!in.read(reinterpret_cast<char*>(&record), sizeof(T))) { error = "Ошибка чтения файла " + path + "."; return false; }
        normalize_record(record); if (record.*member > maxId) maxId = record.*member;
    }
    return true;
}

template <typename T> bool append_record(const string& path, const char magic[4], const T& record, string& error) {
    bool exists = false; uint64_t count = 0;
    if (!validate_file<T>(path, magic, exists, count, error)) return false;
    const string tmp = path + ".tmp"; remove_file(tmp);
    ofstream out(tmp, ios::binary | ios::trunc);
    if (!out) { error = "Не удалось создать временный файл для " + path + "."; return false; }
    if (!write_header(out, path, magic, static_cast<uint32_t>(sizeof(T)), count + 1, error)) { remove_file(tmp); return false; }
    if (exists && count > 0) {
        ifstream in(path, ios::binary);
        if (!in) { error = read_open_error(path); remove_file(tmp); return false; }
        in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));
        T old_record{};
        for (uint64_t i = 0; i < count; ++i) {
            if (!in.read(reinterpret_cast<char*>(&old_record), sizeof(T))) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
            out.write(reinterpret_cast<const char*>(&old_record), sizeof(T));
            if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
        }
        if (in.bad()) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
    }
    out.write(reinterpret_cast<const char*>(&record), sizeof(T));
    if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    out.flush(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    out.close(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    if (!replace_file(tmp, path, error)) { remove_file(tmp); return false; }
    return true;
}

template <typename T> bool update_file(const string& path, const char magic[4], const function<bool(T&, bool&, string&)>& handler, bool& changed, string& error) {
    changed = false; bool exists = false; uint64_t count = 0;
    if (!validate_file<T>(path, magic, exists, count, error)) return false;
    if (!exists) { error = "Файл " + path + " не найден."; return false; }
    if (count == 0) { error = "Файл " + path + " пуст."; return false; }
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));
    const string tmp = path + ".tmp"; remove_file(tmp);
    ofstream out(tmp, ios::binary | ios::trunc);
    if (!out) { error = "Не удалось создать временный файл для " + path + "."; return false; }
    if (!write_header(out, path, magic, static_cast<uint32_t>(sizeof(T)), count, error)) { remove_file(tmp); return false; }
    uint64_t written = 0;
    for (uint64_t i = 0; i < count; ++i) {
        T record{};
        if (!in.read(reinterpret_cast<char*>(&record), sizeof(T))) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
        normalize_record(record);
        bool keep = true;
        if (!handler(record, keep, error)) { remove_file(tmp); return false; }
        if (!keep) continue;
        out.write(reinterpret_cast<const char*>(&record), sizeof(T));
        if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
        ++written;
    }
    if (in.bad()) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
    in.close();
    if (!changed) { out.close(); remove_file(tmp); error = "Запись не найдена."; return false; }
    out.flush(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    out.seekp(0); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    if (!write_header(out, path, magic, static_cast<uint32_t>(sizeof(T)), written, error)) { remove_file(tmp); return false; }
    out.flush(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    out.close(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    if (!replace_file(tmp, path, error)) { remove_file(tmp); return false; }
    return true;
}

template <typename T> bool find_record(const string& path, const char magic[4], const function<bool(const T&)>& predicate, T& out, bool& found, string& error) {
    found = false; bool exists = false; uint64_t count = 0;
    if (!validate_file<T>(path, magic, exists, count, error)) return false;
    if (!exists) { error = "Файл " + path + " не найден."; return false; }
    if (count == 0) return true;
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));
    if (!in) { error = "Ошибка чтения файла " + path + "."; return false; }
    for (uint64_t i = 0; i < count; ++i) {
        T record{};
        if (!in.read(reinterpret_cast<char*>(&record), sizeof(T))) { error = "Ошибка чтения файла " + path + "."; return false; }
        normalize_record(record);
        if (predicate(record)) { out = record; found = true; return true; }
    }
    return true;
}

template <typename T, typename LegacyT> bool migrate_file(const string& path, const char magic[4], const function<T(const LegacyT&, uint64_t)>& convert, string& error) {
    bool exists = false; uint64_t size = 0;
    if (!get_file_size(path, exists, size, error)) return false;
    if (!exists || size == 0) return true;
    if (size >= 4) {
        ifstream probe(path, ios::binary);
        if (!probe) { error = read_open_error(path); return false; }
        char file_magic[4] = {}; probe.read(file_magic, 4);
        if (probe && memcmp(file_magic, magic, 4) == 0) { bool new_exists = false; uint64_t new_count = 0; return validate_file<T>(path, magic, new_exists, new_count, error); }
    }
    if (size % sizeof(LegacyT) != 0) { error = "Нарушен формат файла " + path + "."; return false; }
    uint64_t count = size / sizeof(LegacyT);
    ifstream in(path, ios::binary);
    if (!in) { error = read_open_error(path); return false; }
    const string tmp = path + ".tmp"; remove_file(tmp);
    ofstream out(tmp, ios::binary | ios::trunc);
    if (!out) { error = "Не удалось создать временный файл для " + path + "."; return false; }
    if (!write_header(out, path, magic, static_cast<uint32_t>(sizeof(T)), count, error)) { remove_file(tmp); return false; }
    for (uint64_t i = 0; i < count; ++i) {
        LegacyT old_record{};
        if (!in.read(reinterpret_cast<char*>(&old_record), sizeof(LegacyT))) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
        T record = convert(old_record, i); normalize_record(record);
        out.write(reinterpret_cast<const char*>(&record), sizeof(T));
        if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    }
    if (in.bad()) { error = "Ошибка чтения файла " + path + "."; remove_file(tmp); return false; }
    in.close();
    out.flush(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    out.close(); if (!out) { error = "Ошибка записи файла " + path + "."; remove_file(tmp); return false; }
    if (!replace_file(tmp, path, error)) { remove_file(tmp); return false; }
    return true;
}

}

bool ensure_files_migrated(string& error) {
    error.clear();
    string inner;
    if (!migrate_file<Shop, Shop>(SHOPS_FILE, MAGIC_SHOPS, [](const Shop& old, uint64_t) { return old; }, inner)) { error = "Файл поставщиков: " + inner; return false; }
    if (!migrate_file<Product, LegacyProduct>(PRODUCTS_FILE, MAGIC_PRODUCTS, [](const LegacyProduct& old, uint64_t index) {
        Product record{}; record.id = static_cast<int>(index + 1);
        copy_to_char_array(record.name, cstr(old.name, sizeof(old.name)), sizeof(record.name));
        copy_to_char_array(record.vendor, cstr(old.vendor, sizeof(old.vendor)), sizeof(record.vendor));
        copy_to_char_array(record.date, cstr(old.date, sizeof(old.date)), sizeof(record.date));
        copy_to_char_array(record.package, cstr(old.package, sizeof(old.package)), sizeof(record.package));
        record.price = old.price;
        int count = old.shopCount; if (count < 0) count = 0; if (count > MAX_SHOPS_PER_PRODUCT) count = MAX_SHOPS_PER_PRODUCT;
        record.shopCount = count; for (int i = 0; i < count; ++i) record.shopIds[i] = old.shopIds[i]; record.isDeleted = old.isDeleted; return record;
    }, inner)) { error = "Файл продуктов: " + inner; return false; }
    if (!migrate_file<Product, LegacyProduct>(SECOND_FILE, MAGIC_SECOND, [](const LegacyProduct& old, uint64_t index) {
        Product record{}; record.id = static_cast<int>(index + 1);
        copy_to_char_array(record.name, cstr(old.name, sizeof(old.name)), sizeof(record.name));
        copy_to_char_array(record.vendor, cstr(old.vendor, sizeof(old.vendor)), sizeof(record.vendor));
        copy_to_char_array(record.date, cstr(old.date, sizeof(old.date)), sizeof(record.date));
        copy_to_char_array(record.package, cstr(old.package, sizeof(old.package)), sizeof(record.package));
        record.price = old.price;
        int count = old.shopCount; if (count < 0) count = 0; if (count > MAX_SHOPS_PER_PRODUCT) count = MAX_SHOPS_PER_PRODUCT;
        record.shopCount = count; for (int i = 0; i < count; ++i) record.shopIds[i] = old.shopIds[i]; record.isDeleted = old.isDeleted; return record;
    }, inner)) { error = "Второй файл: " + inner; return false; }
    return true;
}

vector<Shop> get_shops(string& error) {
    vector<Shop> all;
    if (!read_records<Shop>(SHOPS_FILE, MAGIC_SHOPS, false, all, error)) return {};
    vector<Shop> result;
    for (const Shop& shop : all) if (!shop.isDeleted) result.push_back(shop);
    return result;
}

vector<Product> get_products(string& error) {
    vector<Product> all;
    if (!read_records<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, false, all, error)) return {};
    vector<Product> result;
    for (const Product& product : all) if (!product.isDeleted) result.push_back(product);
    return result;
}

bool find_shop_by_id(int id, Shop& out, bool& found, string& error) {
    return find_record<Shop>(SHOPS_FILE, MAGIC_SHOPS, [id](const Shop& shop) { return !shop.isDeleted && shop.id == id; }, out, found, error);
}

bool find_product_by_id(int id, Product& out, bool& found, string& error) {
    return find_record<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, [id](const Product& product) { return !product.isDeleted && product.id == id; }, out, found, error);
}

bool add_shop(const string& name, const string& city, const string& street, const string& house, int& new_id, string& error) {
    error.clear();
    if (name.empty()) { error = "Поле «Название» не заполнено."; return false; }
    if (city.empty()) { error = "Поле «Город» не заполнено."; return false; }
    if (street.empty()) { error = "Поле «Улица» не заполнено."; return false; }
    if (house.empty()) { error = "Поле «Дом/офис» не заполнено."; return false; }
    Shop probe{};
    if (name.size() > sizeof(probe.name) - 1) { error = "Название поставщика слишком длинное (макс. 99 байт)."; return false; }
    if (city.size() > sizeof(probe.city) - 1) { error = "Город слишком длинный (макс. 49 байт)."; return false; }
    if (street.size() > sizeof(probe.street) - 1) { error = "Улица слишком длинная (макс. 99 байт)."; return false; }
    if (house.size() > sizeof(probe.house) - 1) { error = "Дом/офис слишком длинный (макс. 19 байт)."; return false; }
    int maxId = 0;
    if (!max_id<Shop>(SHOPS_FILE, MAGIC_SHOPS, &Shop::id, maxId, error)) return false;
    new_id = maxId + 1;
    Shop shop{}; shop.id = new_id;
    copy_to_char_array(shop.name, name, sizeof(shop.name));
    copy_to_char_array(shop.city, city, sizeof(shop.city));
    copy_to_char_array(shop.street, street, sizeof(shop.street));
    copy_to_char_array(shop.house, house, sizeof(shop.house));
    shop.isDeleted = false;
    return append_record<Shop>(SHOPS_FILE, MAGIC_SHOPS, shop, error);
}

bool add_product(const string& name, const string& vendor, const string& date, const string& package, const string& price_text, const string& shop_ids_text, string& error) {
    error.clear();
    if (name.empty()) { error = "Поле «Название» не заполнено."; return false; }
    if (vendor.empty()) { error = "Поле «Вендор» не заполнено."; return false; }
    if (date.empty()) { error = "Поле «Дата» не заполнено."; return false; }
    if (package.empty()) { error = "Поле «Комплектация» не заполнено."; return false; }
    if (price_text.empty()) { error = "Поле «Цена» не заполнено."; return false; }
    Product probe{};
    if (name.size() > sizeof(probe.name) - 1) { error = "Название продукта слишком длинное (макс. 149 байт)."; return false; }
    if (vendor.size() > sizeof(probe.vendor) - 1) { error = "Вендор слишком длинный (макс. 99 байт)."; return false; }
    if (package.size() > sizeof(probe.package) - 1) { error = "Комплектация слишком длинная (макс. 59 байт)."; return false; }
    if (!is_valid_date(date)) { error = "Неверная дата. Введите существующую дату в формате ДД.ММ.ГГГГ."; return false; }
    double price = 0.0;
    if (!parse_double_strict(price_text, price) || price < 0.0) { error = "Некорректная цена. Введите неотрицательное число."; return false; }
    int shopIds[MAX_SHOPS_PER_PRODUCT] = {};
    int shopCount = 0;
    if (!shop_ids_text.empty()) {
        istringstream ids(shop_ids_text); string token;
        while (ids >> token) {
            int shopId = 0;
            if (!parse_int_strict(token, shopId)) { error = "Некорректный ID поставщика: " + token; return false; }
            Shop shop{}; bool shop_found = false;
            if (!find_shop_by_id(shopId, shop, shop_found, error)) return false;
            if (!shop_found) { error = "Поставщик с ID " + to_string(shopId) + " не найден."; return false; }
            bool duplicate = false;
            for (int i = 0; i < shopCount; ++i) if (shopIds[i] == shopId) { duplicate = true; break; }
            if (!duplicate) {
                if (shopCount >= MAX_SHOPS_PER_PRODUCT) { error = "У продукта может быть не более 10 поставщиков."; return false; }
                shopIds[shopCount++] = shopId;
            }
        }
    }
    int maxId = 0;
    if (!max_id<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, &Product::id, maxId, error)) return false;
    Product product{}; product.id = maxId + 1;
    copy_to_char_array(product.name, name, sizeof(product.name));
    copy_to_char_array(product.vendor, vendor, sizeof(product.vendor));
    copy_to_char_array(product.date, date, sizeof(product.date));
    copy_to_char_array(product.package, package, sizeof(product.package));
    product.price = price; product.shopCount = shopCount;
    for (int i = 0; i < shopCount; ++i) product.shopIds[i] = shopIds[i];
    product.isDeleted = false;
    return append_record<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, product, error);
}

bool edit_shop_fields(int target_id, const string& new_name,
                      const string& new_city, const string& new_street,
                      const string& new_house, string& error) {
    error.clear();
    if (new_name.empty() && new_city.empty() && new_street.empty() && new_house.empty()) {
        error = "Не задано ни одного поля для изменения.";
        return false;
    }

    Shop probe{};
    if (!new_name.empty() && new_name.size() > sizeof(probe.name) - 1) { error = "Название поставщика слишком длинное."; return false; }
    if (!new_city.empty() && new_city.size() > sizeof(probe.city) - 1) { error = "Город слишком длинный."; return false; }
    if (!new_street.empty() && new_street.size() > sizeof(probe.street) - 1) { error = "Улица слишком длинная."; return false; }
    if (!new_house.empty() && new_house.size() > sizeof(probe.house) - 1) { error = "Дом/офис слишком длинный."; return false; }

    Shop old_record{};
    bool found = false;
    if (!find_record<Shop>(SHOPS_FILE, MAGIC_SHOPS,
                           [target_id](const Shop& shop) {
                               return !shop.isDeleted && shop.id == target_id;
                           }, old_record, found, error)) {
        return false;
    }
    if (!found) { error = "Поставщик не найден."; return false; }

    bool changed = false;
    bool ok = update_file<Shop>(SHOPS_FILE, MAGIC_SHOPS,
        [&](Shop& shop, bool& keep, string&) {
            keep = true;
            if (!shop.isDeleted && shop.id == target_id) {
                if (!new_name.empty()) copy_to_char_array(shop.name, new_name, sizeof(shop.name));
                if (!new_city.empty()) copy_to_char_array(shop.city, new_city, sizeof(shop.city));
                if (!new_street.empty()) copy_to_char_array(shop.street, new_street, sizeof(shop.street));
                if (!new_house.empty()) copy_to_char_array(shop.house, new_house, sizeof(shop.house));
                changed = true;
            }
            return true;
        }, changed, error);

    if (!ok) return false;
    if (!changed) { error = "Поставщик не найден."; return false; }
    return true;
}

bool edit_product_fields(int product_id, const string& new_name,
                         const string& new_vendor, const string& new_date,
                         const string& new_package, const string& new_price_text,
                         const string& new_shop_ids, string& error) {
    error.clear();
    if (new_name.empty() && new_vendor.empty() && new_date.empty() &&
        new_package.empty() && new_price_text.empty() && new_shop_ids.empty()) {
        error = "Не задано ни одного поля для изменения.";
        return false;
    }

    Product probe{};
    if (!new_name.empty() && new_name.size() > sizeof(probe.name) - 1) { error = "Название продукта слишком длинное."; return false; }
    if (!new_vendor.empty() && new_vendor.size() > sizeof(probe.vendor) - 1) { error = "Вендор слишком длинный."; return false; }
    if (!new_package.empty() && new_package.size() > sizeof(probe.package) - 1) { error = "Комплектация слишком длинная."; return false; }
    if (!new_date.empty() && !is_valid_date(new_date)) { error = "Неверная дата. Введите существующую дату в формате ДД.ММ.ГГГГ."; return false; }

    double new_price = 0.0;
    if (!new_price_text.empty()) {
        if (!parse_double_strict(new_price_text, new_price) || new_price < 0.0) { error = "Некорректная цена. Введите неотрицательное число."; return false; }
    }

    int new_shop_ids_array[MAX_SHOPS_PER_PRODUCT] = {};
    int new_shop_count = 0;
    const bool clear_shops = (new_shop_ids == "0");
    if (!clear_shops && !new_shop_ids.empty()) {
        istringstream ids(new_shop_ids); string token;
        while (ids >> token) {
            int shopId = 0;
            if (!parse_int_strict(token, shopId)) { error = "Некорректный ID поставщика: " + token; return false; }
            Shop shop{}; bool shop_found = false;
            if (!find_shop_by_id(shopId, shop, shop_found, error)) return false;
            if (!shop_found) { error = "Поставщик с ID " + to_string(shopId) + " не найден."; return false; }
            bool duplicate = false;
            for (int i = 0; i < new_shop_count; ++i) if (new_shop_ids_array[i] == shopId) { duplicate = true; break; }
            if (!duplicate) {
                if (new_shop_count >= MAX_SHOPS_PER_PRODUCT) { error = "У продукта может быть не более 10 поставщиков."; return false; }
                new_shop_ids_array[new_shop_count++] = shopId;
            }
        }
    }

    Product old_record{};
    bool found = false;
    if (!find_record<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS,
                              [product_id](const Product& product) {
                                  return !product.isDeleted && product.id == product_id;
                              }, old_record, found, error)) {
        return false;
    }
    if (!found) { error = "Продукт не найден."; return false; }

    bool changed = false;
    bool ok = update_file<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS,
        [&](Product& product, bool& keep, string&) {
            keep = true;
            if (!product.isDeleted && product.id == product_id) {
                if (!new_name.empty()) copy_to_char_array(product.name, new_name, sizeof(product.name));
                if (!new_vendor.empty()) copy_to_char_array(product.vendor, new_vendor, sizeof(product.vendor));
                if (!new_date.empty()) copy_to_char_array(product.date, new_date, sizeof(product.date));
                if (!new_package.empty()) copy_to_char_array(product.package, new_package, sizeof(product.package));
                if (!new_price_text.empty()) product.price = new_price;
                if (!new_shop_ids.empty()) {
                    product.shopCount = new_shop_count;
                    for (int i = 0; i < new_shop_count; ++i) product.shopIds[i] = new_shop_ids_array[i];
                }
                changed = true;
            }
            return true;
        }, changed, error);

    if (!ok) return false;
    if (!changed) { error = "Продукт не найден."; return false; }
    return true;
}

bool delete_product(int product_id, int shop_id, string& error) {
    error.clear();

    Product old_record{};
    bool found = false;
    if (!find_record<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS,
                              [product_id](const Product& product) {
                                  return !product.isDeleted && product.id == product_id;
                              }, old_record, found, error)) {
        return false;
    }
    if (!found) { error = "Продукт не найден."; return false; }

    Product updated = old_record;
    if (shop_id == 0) {
        updated.isDeleted = true;
    } else {
        int position = -1;
        for (int i = 0; i < updated.shopCount; ++i) {
            if (updated.shopIds[i] == shop_id) { position = i; break; }
        }
        if (position < 0) { error = "Продукт не найден в указанном магазине."; return false; }
        for (int i = position; i < updated.shopCount - 1; ++i) updated.shopIds[i] = updated.shopIds[i + 1];
        --updated.shopCount;
        if (updated.shopCount == 0) updated.isDeleted = true;
    }

    bool changed = false;
    bool ok = update_file<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS,
        [&](Product& product, bool& keep, string&) {
            keep = true;
            if (!product.isDeleted && product.id == product_id) {
                product = updated; changed = true;
            }
            return true;
        }, changed, error);

    if (!ok) return false;
    if (!changed) { error = "Продукт не найден."; return false; }
    return true;
}

vector<Product> search_products_by_key(const string& key, string& error) {
    vector<Product> results;
    error.clear();
    if (key.empty()) { error = "Ключ поиска не задан."; return results; }

    bool exists = false;
    uint64_t count = 0;
    if (!validate_file<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, exists, count, error)) return results;
    if (!exists) { error = "Файл " + string(PRODUCTS_FILE) + " не найден."; return results; }
    if (count == 0) return results;

    ifstream in(PRODUCTS_FILE, ios::binary);
    if (!in) { error = read_open_error(PRODUCTS_FILE); return results; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));

    for (uint64_t i = 0; i < count; ++i) {
        Product product{};
        if (!in.read(reinterpret_cast<char*>(&product), sizeof(Product))) {
            error = "Ошибка чтения файла " + string(PRODUCTS_FILE) + ".";
            results.clear(); return results;
        }
        normalize_record(product);
        if (!product.isDeleted && strcmp(product.name, key.c_str()) == 0) results.push_back(product);
    }

    if (in.bad()) { error = "Ошибка чтения файла " + string(PRODUCTS_FILE) + "."; results.clear(); }
    return results;
}

bool form_second_file(const string& max_price_text, int& count, string& error) {
    count = 0;
    error.clear();

    double max_price = 0.0;
    if (!parse_double_strict(max_price_text, max_price) || max_price < 0.0) {
        error = "Некорректная максимальная цена. Введите неотрицательное число."; return false;
    }

    bool exists = false;
    uint64_t source_count = 0;
    if (!validate_file<Product>(PRODUCTS_FILE, MAGIC_PRODUCTS, exists, source_count, error)) return false;
    if (!exists) { error = "Файл " + string(PRODUCTS_FILE) + " не найден."; return false; }

    ifstream in(PRODUCTS_FILE, ios::binary);
    if (!in) { error = read_open_error(PRODUCTS_FILE); return false; }
    in.seekg(static_cast<streamoff>(sizeof(RecordFileHeader)));

    const string tmp = string(SECOND_FILE) + ".tmp";
    remove_file(tmp);
    ofstream out(tmp, ios::binary | ios::trunc);
    if (!out) { error = "Не удалось создать второй файл."; return false; }

    if (!write_header(out, SECOND_FILE, MAGIC_SECOND, static_cast<uint32_t>(sizeof(Product)), 0, error)) {
        remove_file(tmp); return false;
    }

    for (uint64_t i = 0; i < source_count; ++i) {
        Product product{};
        if (!in.read(reinterpret_cast<char*>(&product), sizeof(Product))) {
            error = "Ошибка чтения файла " + string(PRODUCTS_FILE) + ".";
            remove_file(tmp); return false;
        }
        normalize_record(product);
        if (product.isDeleted || product.price > max_price) continue;

        out.write(reinterpret_cast<const char*>(&product), sizeof(Product));
        if (!out) { error = "Ошибка записи второго файла."; remove_file(tmp); return false; }
        ++count;
    }

    if (in.bad()) { error = "Ошибка чтения файла " + string(PRODUCTS_FILE) + "."; remove_file(tmp); return false; }
    in.close();

    out.flush(); if (!out) { error = "Ошибка записи второго файла."; remove_file(tmp); return false; }
    out.seekp(0);
    if (!out || !write_header(out, SECOND_FILE, MAGIC_SECOND, static_cast<uint32_t>(sizeof(Product)), static_cast<uint64_t>(count), error)) {
        remove_file(tmp); return false;
    }
    out.flush(); if (!out) { error = "Ошибка записи второго файла."; remove_file(tmp); return false; }
    out.close(); if (!out) { error = "Ошибка записи второго файла."; remove_file(tmp); return false; }

    if (!replace_file(tmp, SECOND_FILE, error)) { remove_file(tmp); return false; }
    return true;
}

vector<Product> get_filtered_products(string& error) {
    vector<Product> all;
    if (!read_records<Product>(SECOND_FILE, MAGIC_SECOND, false, all, error)) return {};
    vector<Product> result;
    for (const Product& product : all) if (!product.isDeleted) result.push_back(product);
    return result;
}

bool sort_products_by_field(const vector<Product>& source, SortField field, bool ascending, vector<Product>& out, string& error) {
    error.clear();
    out = source;

    auto compare = [field, ascending](const Product& left, const Product& right) {
        int cmp = 0;
        switch (field) {
            case SortField::Name: cmp = strcmp(left.name, right.name); break;
            case SortField::Vendor: cmp = strcmp(left.vendor, right.vendor); break;
            case SortField::Date: {
                int left_key = date_key(left.date); int right_key = date_key(right.date);
                cmp = (left_key < right_key) ? -1 : (left_key > right_key ? 1 : 0); break;
            }
            case SortField::Price: cmp = (left.price < right.price) ? -1 : (left.price > right.price ? 1 : 0); break;
            case SortField::Package: cmp = strcmp(left.package, right.package); break;
            case SortField::ShopCount: cmp = (left.shopCount < right.shopCount) ? -1 : (left.shopCount > right.shopCount ? 1 : 0); break;
            default: cmp = 0; break;
        }
        if (cmp == 0) cmp = (left.id < right.id) ? -1 : (left.id > right.id ? 1 : 0);
        return ascending ? (cmp < 0) : (cmp > 0);
    };

    stable_sort(out.begin(), out.end(), compare);
    return true;
}

bool filter_products(const vector<Product>& source, SortField field, FilterOp op, const string& value, vector<Product>& out, string& error) {
    out.clear();
    error.clear();
    if (value.empty()) { error = "Введите значение для фильтрации."; return false; }

    bool text_field = (field == SortField::Name || field == SortField::Vendor || field == SortField::Package);
    if (text_field && op != FilterOp::Contains && op != FilterOp::Equals) { error = "Для текстового поля доступны условия «Содержит» и «Равно»."; return false; }
    if (!text_field && op == FilterOp::Contains) { error = "Условие «Содержит» применимо только к текстовым полям."; return false; }

    double numeric_value = 0.0; int integer_value = 0; int date_value = 0;
    if (field == SortField::Price) {
        if (!parse_double_strict(value, numeric_value) || numeric_value < 0.0) { error = "Некорректная цена в условии фильтрации."; return false; }
    } else if (field == SortField::ShopCount) {
        if (!parse_int_strict(value, integer_value) || integer_value < 0) { error = "Некорректное число поставщиков в условии фильтрации."; return false; }
    } else if (field == SortField::Date) {
        if (!is_valid_date(value)) { error = "Неверная дата в условии фильтрации."; return false; }
        date_value = date_key(value);
    }

    for (const Product& product : source) {
        bool match = false;
        if (text_field) {
            string field_value;
            if (field == SortField::Name) field_value = product.name;
            else if (field == SortField::Vendor) field_value = product.vendor;
            else field_value = product.package;

            if (op == FilterOp::Contains) match = field_value.find(value) != string::npos;
            else match = (field_value == value);
        } else if (field == SortField::Price) {
            if (op == FilterOp::Equals) match = fabs(product.price - numeric_value) < 1e-9;
            else if (op == FilterOp::LessOrEqual) match = product.price <= numeric_value;
            else match = product.price >= numeric_value;
        } else if (field == SortField::ShopCount) {
            if (op == FilterOp::Equals) match = product.shopCount == integer_value;
            else if (op == FilterOp::LessOrEqual) match = product.shopCount <= integer_value;
            else match = product.shopCount >= integer_value;
        } else if (field == SortField::Date) {
            int product_key = date_key(product.date);
            if (op == FilterOp::Equals) match = product_key == date_value;
            else if (op == FilterOp::LessOrEqual) match = product_key <= date_value;
            else match = product_key >= date_value;
        }
        if (match) out.push_back(product);
    }
    return true;
}

vector<ProductAvailability> get_analytics(string& error) {
    vector<ProductAvailability> result;
    error.clear();

    vector<Product> products = get_products(error);
    if (!error.empty()) return result;
    vector<Shop> shops = get_shops(error);
    if (!error.empty()) return result;

    for (const Product& product : products) {
        ProductAvailability item;
        item.product_name = product.name;
        for (int i = 0; i < product.shopCount; ++i) {
            bool found = false;
            for (const Shop& shop : shops) {
                if (!shop.isDeleted && shop.id == product.shopIds[i]) {
                    string address = string(shop.city) + ", ул. " + shop.street + ", д. " + shop.house;
                    item.shop_lines.push_back(" -> " + string(shop.name) + " (" + address + ")");
                    found = true; break;
                }
            }
            if (!found) item.shop_lines.push_back(" -> Поставщик с ID " + to_string(product.shopIds[i]) + " не найден");
        }
        result.push_back(item);
    }
    return result;
}
