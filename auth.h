#ifndef AUTH_H
#define AUTH_H

#include <cstdint>
#include <string>


std::uint64_t Hash(const std::string& password);


std::uint64_t HashWithSalt(std::uint64_t salt, const std::string& password);


bool check_or_set_password(const std::string& password, bool& first_run, std::string& error);

#endif
