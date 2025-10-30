#ifndef ARGPARSER_H
#define ARGPARSER_H

#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Option.h"

namespace ArgumentParser {
class ArgParser {
 public:
  class Args {
   public:
    virtual std::string_view get(std::size_t index) = 0;

    virtual std::size_t size() = 0;

    virtual ~Args() = default;
  };

 private:
  struct State {
    std::optional<std::size_t> opt_index;
    std::size_t pos_opt_index = 0;
    std::size_t arg_start = 0;
    std::optional<std::size_t> multipos_stop;
    std::size_t arg_index = 0;
  };

  using OptionVariant =
      std::variant<Option<bool>, Option<int>, Option<std::string> >;

  std::string_view name;
  std::vector<OptionVariant> options;
  std::optional<std::size_t> help_opt_index;
  State state;
  std::unique_ptr<Args> args;

  std::optional<std::size_t> FindOptIndexByShortName(char short_name) {
    auto opt = std::ranges::find_if(options, [short_name](auto var_opt) {
      return std::visit(
          [short_name](auto &opt) { return opt.GetShortName() == short_name; },
          var_opt);
    });

    if (opt == options.end()) return std::nullopt;

    return static_cast<std::size_t>(std::distance(options.begin(), opt));
  }

  std::optional<std::size_t> FindOptIndexByLongName(
      std::string_view long_name) {
    auto opt = std::ranges::find_if(options, [long_name](auto var_opt) {
      return std::visit(
          [long_name](auto &opt) { return opt.GetLongName() == long_name; },
          var_opt);
    });

    if (opt == options.end()) return std::nullopt;

    return static_cast<std::size_t>(std::distance(options.begin(), opt));
  }

  template <typename T>
  Option<T> &FindOptByShortNameUnchecked(char short_name) {
    auto iter = std::ranges::find_if(options, [short_name](auto var_opt) {
      auto opt = std::get_if<Option<T> >(&var_opt);

      return opt != nullptr && opt->GetShortName() == short_name;
    });

    if (iter == options.end())
      throw std::invalid_argument("Option does not exist");

    return std::get<Option<T> >(*iter);
  };

  template <typename T>
  Option<T> &FindOptByLongNameUnchecked(std::string_view long_name) {
    auto iter = std::ranges::find_if(options, [long_name](auto var_opt) {
      auto opt = std::get_if<Option<T> >(&var_opt);

      return opt != nullptr && opt->GetLongName() == long_name;
    });

    if (iter == options.end())
      throw std::invalid_argument("Option does not exist");

    return std::get<Option<T> >(*iter);
  };

 public:
  explicit ArgParser(std::string_view name);

  bool Parse(int argc, char *argv[]);

  bool Parse(std::vector<std::string> const &args);

#define ARG_PARSER_DECLARE_OPTION_CONSTRUCTORS(type, name)         \
  Option<type> &name(char short_name, std::string_view long_name,  \
                     std::string_view description);                \
  Option<type> &name(char short_name, std::string_view long_name); \
  Option<type> &name(std::string_view long_name,                   \
                     std::string_view description);                \
  Option<type> &name(char short_name);                             \
  Option<type> &name(std::string_view long_name);

  ARG_PARSER_DECLARE_OPTION_CONSTRUCTORS(bool, AddFlag);

  ARG_PARSER_DECLARE_OPTION_CONSTRUCTORS(int, AddIntArgument);

  ARG_PARSER_DECLARE_OPTION_CONSTRUCTORS(std::string, AddStringArgument);

#undef ARG_PARSER_DECLARE_OPTION_CONSTRUCTORS

#define ARG_PARSER_DECLARE_OPTION_VALUE_GETTERS(type, name) \
  type name(char short_name);                               \
  type name(char short_name, std::size_t index);            \
  type name(std::string_view long_name);                    \
  type name(std::string_view long_name, std::size_t index);

  ARG_PARSER_DECLARE_OPTION_VALUE_GETTERS(bool, GetFlag);

  ARG_PARSER_DECLARE_OPTION_VALUE_GETTERS(int, GetIntValue);

  ARG_PARSER_DECLARE_OPTION_VALUE_GETTERS(std::string, GetStringValue);

#undef ARG_PARSER_DECLARE_OPTION_VALUE_GETTERS

  void AddHelp(char short_name, std::string_view long_name,
               std::string_view description);

  bool Help();

  std::string HelpDescription();

  void Reset();

  std::size_t GetCount(char short_name);

  std::size_t GetCount(std::string_view long_name);

  bool IsStateValid();

  bool ProcessArgument();
};
}  // namespace ArgumentParser
#endif  // ARGPARSER_H
