// A library for dhbundle_selftest: it reports the resources folder of whatever bundle it is copied into, as a
// plugin's own code does.
#include "DhBundle.h"

#include <string>

extern "C"
#if defined(__GNUC__)
    __attribute__ ((visibility ("default")))
#endif
const char* dhbundle_test_where()
{
    static std::string where;
    where = dhbundle::resourcesFolderOf (reinterpret_cast<const void*> (&dhbundle_test_where));
    return where.c_str();
}
