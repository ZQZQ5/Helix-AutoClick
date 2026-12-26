#pragma once

// Mini cadre de test, sans dépendance. Un exécutable par fichier test_*.cpp :
//   TEST(nom) { CHECK(condition); CHECK_EQ(a, b); }
//   HELIX_TEST_MAIN()
// Lancer sans argument exécute tout ; avec des noms, seulement ceux-là ; avec « --part 2/4 »,
// le deuxième quart des tests, pour lancer les suites lentes en parallèle.

#include <cstdio>
#include <sstream>
#include <string>
#include <vector>

namespace helix::testing {

struct Case {
    const char* name;
    void (*run)();
};

inline std::vector<Case>& cases() {
    static std::vector<Case> all;
    return all;
}
inline int& failures() {
    static int count = 0;
    return count;
}
inline const char*& current() {
    static const char* name = "";
    return name;
}

struct Register {
    Register(const char* name, void (*run)()) { cases().push_back({name, run}); }
};

inline void fail(const char* file, int line, const std::string& what) {
    std::printf("ECHEC %s  %s:%d  %s\n", current(), file, line, what.c_str());
    ++failures();
}

template <class A, class B>
void checkEqual(const char* file, int line, const char* text, const A& a, const B& b) {
    if (a == b) return;
    std::ostringstream out;
    out << text << "  (" << a << " / " << b << ")";
    fail(file, line, out.str());
}

inline int runAll(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);  // Les échecs d'avant un plantage restent lisibles.
    int part = 1;
    int parts = 1;
    const bool split = argc == 3 && std::string(argv[1]) == "--part" &&
                       std::sscanf(argv[2], "%d/%d", &part, &parts) == 2;
    int ran = 0;
    int index = 0;
    for (const Case& c : cases()) {
        bool wanted = argc < 2 || (split && index++ % parts == part - 1);
        for (int i = 1; i < argc && !split; ++i) wanted = wanted || std::string(argv[i]) == c.name;
        if (!wanted) continue;
        current() = c.name;
        c.run();
        ++ran;
    }
    std::printf("%d test(s), %d echec(s)\n", ran, failures());
    return ran > 0 && failures() == 0 ? 0 : 1;
}

}  // namespace helix::testing

#define TEST(name)                                                              \
    static void test_##name();                                                  \
    static const helix::testing::Register register_##name{#name, test_##name}; \
    static void test_##name()
#define CHECK(condition) \
    ((condition) ? (void)0 : helix::testing::fail(__FILE__, __LINE__, #condition))
#define CHECK_EQ(a, b) helix::testing::checkEqual(__FILE__, __LINE__, #a " == " #b, (a), (b))
#define HELIX_TEST_MAIN() \
    int main(int argc, char** argv) { return helix::testing::runAll(argc, argv); }
