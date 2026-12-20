// Exercises util::get_env: a set variable reads back its value, an unset one
// reads as nullopt, and on the standard CRT an empty value is present rather
// than unset.
#include <tui++/util/env.h>

#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>

using namespace tui;

#define CHECK(cond)                                                \
  do {                                                             \
    if (not(cond)) {                                               \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, \
                   #cond);                                         \
      std::abort();                                                \
    }                                                              \
  } while (0)

namespace {

#if defined(_WIN32)
bool set_env(char const *name, char const *value) {
  return _putenv_s(name, value) == 0;
}

bool unset_env(char const *name) {
  // _putenv_s removes the variable when the value is empty.
  return _putenv_s(name, "") == 0;
}
#else
bool set_env(char const *name, char const *value) {
  return setenv(name, value, 1) == 0;
}

bool unset_env(char const *name) {
  return unsetenv(name) == 0;
}
#endif

}

void test_Env() {
  constexpr auto NAME = "TUI_TEST_ENV";
  CHECK(unset_env(NAME));
  CHECK(not util::get_env(NAME).has_value());

  CHECK(set_env(NAME, "FULL"));
  CHECK(util::get_env(NAME) == std::optional<std::string> { "FULL" });

  CHECK(set_env(NAME, "full"));
  CHECK(util::get_env(NAME) == std::optional<std::string> { "full" });

#if not defined(_WIN32)
  // The standard getenv returns a non-null pointer for an empty value, so it
  // is present rather than unset; full_image_glyphs() relies on that.
  CHECK(set_env(NAME, ""));
  auto const empty = util::get_env(NAME);
  CHECK(empty.has_value());
  CHECK(empty->empty());
#endif

  CHECK(unset_env(NAME));
  CHECK(not util::get_env(NAME).has_value());
  std::fprintf(stderr, "test_Env: ok\n");
}
