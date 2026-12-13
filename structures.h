#ifndef STRUCTURES_H
#define STRUCTURES_H

#include <cstdint>

// Название программы (п. 1.1 ТЗ). При необходимости замените на название из карточки варианта.
constexpr const char* PROGRAM_NAME = "Справочная система продуктов ИБ";

constexpr const char* SHOPS_FILE = "shops.bin";
constexpr const char* PRODUCTS_FILE = "products.bin";
constexpr const char* SECOND_FILE = "filtered_products.bin";
constexpr const char* AUTH_FILE = "auth.dat";

constexpr int MAX_SHOPS_PER_PRODUCT = 10;

struct Shop {
    int id;                 // Уникальный идентификатор поставщика
    char name[100];         // Название поставщика
    char city[50];          // Город
    char street[100];       // Улица
    char house[20];         // Дом/офис
    bool isDeleted;         // Признак логического удаления
};

struct Product {
    int id;                 // Уникальный идентификатор продукта
    char name[150];         // Название продукта
    char vendor[100];       // Вендор
    char date[12];          // Дата в формате ДД.ММ.ГГГГ
    char package[60];       // Комплектация
    double price;           // Цена
    int shopIds[MAX_SHOPS_PER_PRODUCT]; // ID поставщиков
    int shopCount;          // Количество поставщиков
    bool isDeleted;         // Признак логического удаления
};

enum class SortField {
    Name = 0,
    Vendor,
    Date,
    Price,
    Package,
    ShopCount
};

enum class FilterOp {
    Contains = 0,
    Equals,
    LessOrEqual,
    GreaterOrEqual
};

#endif
