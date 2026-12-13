#ifndef SERVICES_H
#define SERVICES_H

#include "structures.h"

#include <string>
#include <vector>


bool ensure_files_migrated(std::string& error);


std::vector<Shop> get_shops(std::string& error);
std::vector<Product> get_products(std::string& error);


bool find_shop_by_id(int id, Shop& out, bool& found, std::string& error);
bool find_product_by_id(int id, Product& out, bool& found, std::string& error);


bool add_shop(const std::string& name, const std::string& city,
              const std::string& street, const std::string& house,
              int& new_id, std::string& error);

bool add_product(const std::string& name, const std::string& vendor,
                 const std::string& date, const std::string& package,
                 const std::string& price_text, const std::string& shop_ids_text,
                 std::string& error);


bool edit_shop_fields(int target_id, const std::string& new_name,
                      const std::string& new_city, const std::string& new_street,
                      const std::string& new_house, std::string& error);

bool edit_product_fields(int product_id, const std::string& new_name,
                         const std::string& new_vendor, const std::string& new_date,
                         const std::string& new_package, const std::string& new_price_text,
                         const std::string& new_shop_ids, std::string& error);



bool delete_product(int product_id, int shop_id, std::string& error);

std::vector<Product> search_products_by_key(const std::string& key, std::string& error);


bool form_second_file(const std::string& max_price_text, int& count, std::string& error);
std::vector<Product> get_filtered_products(std::string& error);


bool sort_products_by_field(const std::vector<Product>& source, SortField field,
                            bool ascending, std::vector<Product>& out, std::string& error);

bool filter_products(const std::vector<Product>& source, SortField field, FilterOp op,
                     const std::string& value, std::vector<Product>& out, std::string& error);


struct ProductAvailability {
    std::string product_name;
    std::vector<std::string> shop_lines;
};
std::vector<ProductAvailability> get_analytics(std::string& error);

#endif
