#include "ArgParser.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "Option.h"

namespace ArgumentParser {
namespace {
class CStyleArgs : public ArgParser::Args {
  int argc;
  char **argv;

  std::string_view get(std::size_t index) override { return {argv[index]}; }

  std::size_t size() override { return argc; }

 public:
  CStyleArgs(int argc, char *argv[]) : argc(argc), argv(argv) {};
};

class StringArgs : public ArgParser::Args {
  const std::span<const std::string> args;

  std::string_view get(std::size_t index) override { return args[index]; }

  std::size_t size() override { return args.size(); }

 public:
  explicit StringArgs(std::span<const std::string> span) : args(span) {}
};
}  // namespace

ArgParser::ArgParser(std::string_view name) : name(name) {}

bool ArgParser::ProcessArgument() {
  auto arg = args->get(state.arg_index);

  if (state.opt_index) {
    if (auto int_opt = std::get_if<Option<int>>(&options[*state.opt_index])) {
      if (int num; std::from_chars(arg.data() + state.arg_start,
                                   arg.data() + arg.size(), num)
                       .ec == std::errc()) {
        int_opt->AddValue(num);
      } else {
        return false;
      }
    } else if (auto str_opt = std::get_if<Option<std::string>>(
                   &options[*state.opt_index])) {
      str_opt->AddValue(std::string(arg.substr(state.arg_start)));
    } else {
      return false;
    }

    state.opt_index.reset();
    ++state.arg_index;
    state.arg_start = 0;

    return true;
  }

  auto len = arg.size();

  if (len > 1 && arg[0] == '-') {
    if (len != 2 && arg[1] == '-') {
      auto delim_pos = arg.find('=');
      state.opt_index = FindOptIndexByLongName(arg.substr(2, delim_pos - 2));

      if (!state.opt_index) return false;

      if (auto opt = std::get_if<Option<bool>>(&options[*state.opt_index])) {
        opt->AddValue(true);

        if (help_opt_index && help_opt_index == state.opt_index) return true;

        state.opt_index.reset();
      } else if (delim_pos < len - 1) {
        state.arg_start = delim_pos + 1;
      }
    } else {
      for (std::size_t arg_offset = 1; arg_offset < arg.size(); ++arg_offset) {
        state.opt_index = FindOptIndexByShortName(arg[arg_offset]);

        if (!state.opt_index) return false;

        if (auto opt = std::get_if<Option<bool>>(&options[*state.opt_index])) {
          opt->AddValue(true);

          if (help_opt_index && help_opt_index == state.opt_index) return true;

          state.opt_index.reset();
        } else if (len != 2) {
          if (arg_offset != arg.size() - 1)
            state.arg_start = arg.substr(arg_offset).find('=') == 1
                                  ? arg_offset + 2
                                  : arg_offset + 1;

          break;
        }
      }
    }

    if (!state.arg_start) ++state.arg_index;

    return true;
  }

  if (state.pos_opt_index == options.size()) return false;

  bool positional = std::visit([](auto opt) { return opt.IsPositional(); },
                               options[state.pos_opt_index]);
  bool multi_value = std::visit([](auto opt) { return opt.IsMultiValue(); },
                                options[state.pos_opt_index]);

  if (positional && multi_value &&
      (!state.multipos_stop || state.arg_index < state.multipos_stop)) {
    if (!state.multipos_stop) {
      state.multipos_stop = args->size();

      for (auto i = options.size(); --i != state.pos_opt_index;) {
        if (std::visit([](auto opt) { return opt.IsPositional(); },
                       options[i])) {
          while (args->get(--*state.multipos_stop)[0] == '-' &&
                 state.multipos_stop > state.arg_index);

          if (state.multipos_stop == state.arg_index) return false;
        }
      }
    }

    state.opt_index = state.pos_opt_index;
  } else {
    if (state.multipos_stop && state.arg_index == state.multipos_stop)
      ++state.pos_opt_index;

    for (; state.pos_opt_index < options.size() &&
           !std::visit([](auto opt) { return opt.IsPositional(); },
                       options[state.pos_opt_index]);
         ++state.pos_opt_index);

    if (state.pos_opt_index == options.size()) return false;

    if (!std::visit([](auto opt) { return opt.IsMultiValue(); },
                    options[state.pos_opt_index])) {
      state.opt_index = state.pos_opt_index++;
    }
  }

  return true;
}

bool ArgParser::Parse(int argc, char *argv[]) {
  Reset();
  this->args = std::make_unique<CStyleArgs>(CStyleArgs(argc - 1, argv + 1));

  while (state.arg_index < argc - 1) {
    if (!ProcessArgument()) return false;

    if (help_opt_index && help_opt_index == state.opt_index) return true;
  }

  return IsStateValid();
}

bool ArgParser::Parse(std::vector<std::string> const &args) {
  Reset();

  this->args = std::make_unique<StringArgs>(
      StringArgs(args.empty() ? std::span<std::string>()
                              : std::span(args.begin() + 1, args.end())));

  while (state.arg_index < this->args->size()) {
    if (!ProcessArgument()) return false;

    if (help_opt_index && help_opt_index == state.opt_index) return true;
  }

  return IsStateValid();
}

#define ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(type, fallback, option) \
  auto &opt = std::get<Option<type>>(options.emplace_back(option));     \
  if (fallback) opt.Default(*fallback);                                 \
  return opt;

#define ARG_PARSER_DEFINE_OPTION_CONSTRUCTORS(type, name, fallback)            \
  Option<type> &ArgParser::name(char short_name, std::string_view long_name,   \
                                std::string_view description) {                \
    ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(                                   \
        type, fallback, Option<type>(short_name, long_name, description));     \
  }                                                                            \
  Option<type> &ArgParser::name(char short_name, std::string_view long_name) { \
    ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(                                   \
        type, fallback, Option<type>(short_name, long_name));                  \
  }                                                                            \
  Option<type> &ArgParser::name(std::string_view long_name,                    \
                                std::string_view description) {                \
    ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(                                   \
        type, fallback, Option<type>(long_name, description));                 \
  }                                                                            \
  Option<type> &ArgParser::name(char short_name) {                             \
    ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(type, fallback,                    \
                                            Option<type>(short_name));         \
  }                                                                            \
  Option<type> &ArgParser::name(std::string_view long_name) {                  \
    ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY(type, fallback,                    \
                                            Option<type>(long_name));          \
  }

ARG_PARSER_DEFINE_OPTION_CONSTRUCTORS(bool, AddFlag, std::optional(false));

ARG_PARSER_DEFINE_OPTION_CONSTRUCTORS(int, AddIntArgument,
                                      std::optional<int>());

ARG_PARSER_DEFINE_OPTION_CONSTRUCTORS(std::string, AddStringArgument,
                                      std::optional<std::string>());

#undef ARG_PARSER_MAKE_OPTION_CONSTRUCTOR_BODY
#undef ARG_PARSER_DEFINE_OPTION_CONSTRUCTORS

#define ARG_PARSER_DEFINE_OPTION_VALUE_GETTERS(type, name)                 \
  type ArgParser::name(char short_name) {                                  \
    return *FindOptByShortNameUnchecked<type>(short_name).GetValue();      \
  }                                                                        \
  type ArgParser::name(char short_name, std::size_t index) {               \
    return *FindOptByShortNameUnchecked<type>(short_name).GetValue(index); \
  }                                                                        \
  type ArgParser::name(std::string_view long_name) {                       \
    return *FindOptByLongNameUnchecked<type>(long_name).GetValue();        \
  }                                                                        \
  type ArgParser::name(std::string_view long_name, std::size_t index) {    \
    return *FindOptByLongNameUnchecked<type>(long_name).GetValue(index);   \
  }

ARG_PARSER_DEFINE_OPTION_VALUE_GETTERS(bool, GetFlag);
ARG_PARSER_DEFINE_OPTION_VALUE_GETTERS(int, GetIntValue);
ARG_PARSER_DEFINE_OPTION_VALUE_GETTERS(std::string, GetStringValue);

#undef ARG_PARSER_DEFINE_OPTION_VALUE_GETTERS

void ArgParser::AddHelp(char short_name, std::string_view long_name,
                        std::string_view description) {
  AddFlag(short_name, long_name, description);
  help_opt_index = options.size() - 1;
}

bool ArgParser::Help() {
  return help_opt_index &&
         *std::get<Option<bool>>(options[*help_opt_index]).GetValue();
}

std::string ArgParser::HelpDescription() {
  std::string desc;
  desc += name;
  desc += '\n';

  if (help_opt_index) {
    desc += std::visit([](auto opt) { return opt.GetDescription(); },
                       options[*help_opt_index]);

    desc += '\n';
  }

  desc += '\n';
  std::size_t max_spec_len = 0;
  bool has_any_short = false;

  for (std::size_t i = 0; i < options.size(); ++i) {
    if (help_opt_index && i == *help_opt_index) continue;

    auto positional =
        std::visit([](auto opt) { return opt.IsPositional(); }, options[i]);

    auto [short_name, long_name] = std::visit(
        [](auto opt) {
          return std::pair(opt.GetShortName(), opt.GetLongName());
        },
        options[i]);

    std::size_t spec_len = 0;

    if (positional) {
      if (long_name) {
        spec_len += long_name->size();
      }
    } else {
      if (short_name) {
        has_any_short = true;
        spec_len += std::char_traits<char>::length("-a");
      }

      if (long_name) {
        spec_len += std::char_traits<char>::length("--") + long_name->size();
      }

      if (short_name && long_name) {
        spec_len += std::char_traits<char>::length(", ");
      }

      if (!std::holds_alternative<Option<bool>>(options[i])) {
        spec_len += 3;
      }

      if (std::holds_alternative<Option<int>>(options[i])) {
        spec_len += std::char_traits<char>::length("int");
      } else if (std::holds_alternative<Option<std::string>>(options[i])) {
        spec_len += std::char_traits<char>::length("string");
      }
    }

    max_spec_len = std::max(spec_len, max_spec_len);
  }

  for (std::size_t i = 0; i < options.size(); ++i) {
    if (help_opt_index && i == *help_opt_index) continue;

    auto &opt = options[i];
    std::size_t spec_len = 0;

    auto [short_name, long_name] = std::visit(
        [](auto opt) {
          return std::pair(opt.GetShortName(), opt.GetLongName());
        },
        options[i]);

    auto positional =
        std::visit([](auto opt) { return opt.IsPositional(); }, opt);
    auto is_flag = std::holds_alternative<Option<bool>>(opt);

    if (positional) {
      if (long_name) {
        desc += "    ";
        desc += *long_name;
        spec_len += 4 + long_name->size();
      } else {
        desc.append(max_spec_len, ' ');
        spec_len += max_spec_len;
      }

      desc.append(max_spec_len - spec_len, ' ');
      desc += "  ";
    } else {
      if (short_name) {
        desc += '-';
        desc += *short_name;
        spec_len += 2;
      }

      if (long_name) {
        if (short_name) {
          desc += ", ";
          spec_len += 2;
        } else if (has_any_short) {
          desc += "    ";
          spec_len += 4;
        }

        desc += "--";
        desc += *long_name;
        spec_len += 2 + long_name->size();
      }

      if (!is_flag) {
        desc += long_name ? '=' : ' ';
        spec_len += 3;
      }
    }

    if (!is_flag) {
      desc += '<';

      if (std::holds_alternative<Option<int>>(opt)) {
        desc += "int";
        spec_len += 3;
      } else if (std::holds_alternative<Option<std::string>>(opt)) {
        desc += "string";
        spec_len += 6;
      }

      desc += '>';
    }

    desc += "  ";

    if (!positional) {
      desc.append(max_spec_len - spec_len, ' ');
    }

    desc += std::visit([](auto opt) { return opt.GetDescription(); }, opt);

    auto multi_value =
        std::visit([](auto opt) { return opt.IsMultiValue(); }, opt);
    auto has_default =
        std::visit([](auto opt) { return opt.HasDefault(); }, opt);

    if (multi_value ||
        (has_default &&
         !(is_flag && !*std::get<Option<bool>>(opt).GetDefault()))) {
      desc += " [";

      if (multi_value) {
        auto min_count =
            std::visit([](auto opt) { return opt.GetMinCount(); }, opt);
        desc += "repeated";

        if (min_count) {
          desc += ", min args = ";
          desc += std::to_string(min_count);
        }
      }

      if (has_default) {
        if (multi_value) {
          desc += ", ";
        }

        desc += "default = ";

        if (std::holds_alternative<Option<bool>>(opt)) {
          desc += "true";
        } else if (auto int_opt = std::get_if<Option<int>>(&opt)) {
          desc += std::to_string(*int_opt->GetDefault());
        } else if (auto str_opt = std::get_if<Option<std::string>>(&opt)) {
          desc += *str_opt->GetDefault();
        }
      }

      desc += ']';
    }

    desc += '\n';
  }

  if (help_opt_index) {
    desc += '\n';
    auto &help = options[*help_opt_index];
    desc += '-';
    desc += *std::visit([](auto opt) { return opt.GetShortName(); }, help);
    desc += ", --";
    desc += *std::visit([](auto opt) { return opt.GetLongName(); }, help);
    desc += "  Display this help and exit\n";
  }

  return desc;
}

void ArgParser::Reset() {
  state = State();

  for (auto &var_opt : options) {
    std::visit([](auto opt) { opt.ResetValue(); }, var_opt);
  }
}

bool ArgParser::IsStateValid() {
  return std::ranges::all_of(options, [](auto opt) {
    return std::visit([](auto opt) { return opt.IsStateValid(); }, opt);
  });
}

std::size_t ArgParser::GetCount(char short_name) {
  auto index = FindOptIndexByShortName(short_name);

  if (!index) throw std::invalid_argument("Option does not exist");

  return std::visit([](auto opt) { return opt.GetCount(); }, options[*index]);
}

std::size_t ArgParser::GetCount(std::string_view long_name) {
  auto index = FindOptIndexByLongName(long_name);

  if (!index) throw std::invalid_argument("Option does not exist");

  return std::visit([](auto opt) { return opt.GetCount(); }, options[*index]);
}
}  // namespace ArgumentParser
