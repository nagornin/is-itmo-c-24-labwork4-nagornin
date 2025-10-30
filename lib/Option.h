#ifndef OPTION_H
#define OPTION_H

#include <optional>
#include <string_view>
#include <variant>
#include <vector>

namespace ArgumentParser {
template <typename T>
class Option {
  std::optional<char> short_name;
  std::optional<std::string_view> long_name;
  std::string_view description;
  std::variant<std::optional<T>, std::vector<T> > value;

  std::variant<std::monostate, std::reference_wrapper<T>,
               std::reference_wrapper<std::vector<T> > >
      value_ref;

  std::optional<T> default_value;
  bool positional = false;
  std::size_t min_count = 0;

 public:
  Option(char short_name, std::string_view long_name,
         std::string_view description)
      : short_name(short_name),
        long_name(long_name),
        description(description) {}

  Option(char short_name, std::string_view long_name)
      : short_name(short_name), long_name(long_name) {};

  Option(std::string_view long_name, std::string_view description)
      : long_name(long_name), description(description) {};

  explicit Option(char short_name) : short_name(short_name) {};

  explicit Option(std::string_view long_name) : long_name(long_name) {};

  Option<T> &MultiValue(size_t min_count = 0) {
    value = std::vector<T>();
    this->min_count = min_count;

    return *this;
  }

  Option<T> &Positional() {
    positional = true;

    return *this;
  }

  Option<T> &StoreValue(T &value) {
    value_ref = value;

    return *this;
  }

  Option<T> &StoreValues(std::vector<T> &values) {
    value_ref = values;

    return *this;
  }

  Option<T> &Default(T value) {
    default_value = std::optional(value);

    return *this;
  }

  std::optional<T> GetDefault() { return default_value; }

  bool HasDefault() { return default_value.has_value(); }

  std::size_t GetMinCount() { return min_count; }

  std::optional<T> GetValue() {
    auto opt = std::get<std::optional<T> >(value);

    return opt ? opt : default_value;
  }

  std::optional<T> GetValue(std::size_t index) {
    auto vec = std::get<std::vector<T> >(value);

    if (index < vec.size()) return vec[index];

    return std::nullopt;
  }

  void ResetValue() {
    if (auto val_opt = std::get_if<std::optional<T> >(&value)) {
      val_opt->reset();
    } else {
      std::get<std::vector<T> >(value).clear();
    }
  }

  std::optional<char> GetShortName() { return short_name; }

  std::optional<std::string_view> GetLongName() { return long_name; }

  bool IsPositional() { return positional; }

  bool IsMultiValue() { return std::holds_alternative<std::vector<T> >(value); }

  bool IsStateValid() {
    if (auto vec = std::get_if<std::vector<T> >(&value))
      return vec->size() >= min_count;

    bool d = std::get<std::optional<T> >(value).has_value() ||
             default_value.has_value();

    return d;
  }

  void AddValue(T value) {
    if (auto val_opt = std::get_if<std::optional<T> >(&this->value)) {
      *val_opt = value;
    } else {
      std::get<std::vector<T> >(this->value).push_back(value);
    }

    if (auto val_ref = std::get_if<std::reference_wrapper<T> >(&value_ref)) {
      val_ref->get() = value;
    } else if (auto vec_ref =
                   std::get_if<std::reference_wrapper<std::vector<T> > >(
                       &value_ref)) {
      vec_ref->get().push_back(value);
    }
  }

  std::size_t GetCount() {
    if (auto vec = std::get_if<std::vector<T> >(&value)) return vec->size();

    throw std::logic_error("Option is not MultiValue");
  }

  std::string_view GetDescription() { return description; }
};
}  // namespace ArgumentParser
#endif  // OPTION_H
