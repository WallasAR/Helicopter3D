#pragma once

#include <string>
#include <utility>
#include <variant>

namespace h3d {

struct Error {
    std::string message;
};

template <typename T> class Result {
  public:
    static Result ok(T value) {
        return Result(std::move(value));
    }
    static Result err(std::string message) {
        return Result(Error{std::move(message)});
    }

    bool is_ok() const {
        return std::holds_alternative<T>(data_);
    }
    bool is_err() const {
        return std::holds_alternative<Error>(data_);
    }
    explicit operator bool() const {
        return is_ok();
    }

    const T& value() const {
        return std::get<T>(data_);
    }
    T& value() {
        return std::get<T>(data_);
    }
    const Error& error() const {
        return std::get<Error>(data_);
    }

  private:
    explicit Result(T value) : data_(std::move(value)) {}
    explicit Result(Error error) : data_(std::move(error)) {}

    std::variant<T, Error> data_;
};

template <> class Result<void> {
  public:
    static Result ok() {
        return Result(true, {});
    }
    static Result err(std::string message) {
        return Result(false, std::move(message));
    }

    bool is_ok() const {
        return ok_;
    }
    bool is_err() const {
        return !ok_;
    }
    explicit operator bool() const {
        return ok_;
    }

    const Error& error() const {
        return error_;
    }

  private:
    Result(bool ok, std::string message) : ok_(ok), error_{std::move(message)} {}

    bool ok_ = false;
    Error error_;
};

} // namespace h3d
