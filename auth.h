#ifndef AUTH_H
#define AUTH_H

#include <cstdint>
#include <string>

using namespace std;

string Hash(const string& password);

bool check_or_set_password(const string& password, bool& first_run, string& error);

#endif
