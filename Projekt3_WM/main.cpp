#include <iostream>
#include "HashMap.h"

int main() {
    
    HashMap<int, int> m;
    m.insert(10, 123);
    m.insert(20, 456);

    std::cout << "m[10] = " << m[10] << "\n";
    std::cout << "m[20] = " << m[20] << "\n";

    
    std::cout << "m[99] (before set) = " << m[99] << "\n";
    m[99] = 777;
    std::cout << "m[99] (after set)  = " << m[99] << "\n";

    std::cout << "\nIteracja po m:\n";
    for (auto it = m.begin(); it != m.end(); ++it) {
        auto e = *it;
        std::cout << "key=" << e.key << " value=" << e.value << "\n";
    }

    
    HashMap<const char*, int> ms;
    ms.insert("ala", 1);
    ms.insert("kot", 2);

    std::cout << "\nms[\"ala\"] = " << ms["ala"] << "\n";

    ms["pies"] = 3;

    std::cout << "\nIteracja po ms:\n";
    for (auto it = ms.begin(); it != ms.end(); ++it) {
        auto e = *it;
        std::cout << "key=" << e.key << " value=" << e.value << "\n";
    }

    return 0;
}
