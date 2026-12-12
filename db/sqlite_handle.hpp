/**
 * @file sqlite_handle.hpp
 * @brief Owners of SQLite connections and statements.
 */
#ifndef PARKING_SQLITE_HANDLE_HPP
#define PARKING_SQLITE_HANDLE_HPP

#include <sqlite3.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace parking {

/** A failed SQLite operation. */
class DatabaseError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

/** A prepared statement. Parameters are bound in order with bind(). */
class Statement {
public:
    /** @throws DatabaseError when the SQL is not valid. */
    Statement(sqlite3 *connection, const char *sql);

    Statement &bind(int64_t value);
    Statement &bind(double value);
    Statement &bind(const std::string &value);
    /** Binds NULL when there is no value. */
    template <typename T>
    Statement &bind(const std::optional<T> &value)
    {
        return value ? bind(*value) : bind_null();
    }

    /**
     * @brief Runs the statement up to its next row.
     * @return true when there is a row.
     * @throws DatabaseError when the statement fails.
     */
    bool step();

    int64_t integer(int column) const;
    double real(int column) const;
    std::string text(int column) const;

private:
    struct Finalizer {
        void operator()(sqlite3_stmt *statement) const { sqlite3_finalize(statement); }
    };

    Statement &bind_null();
    Statement &check(int result);

    sqlite3 *connection_;
    std::unique_ptr<sqlite3_stmt, Finalizer> statement_;
    int next_parameter_ = 1;
};

/** Rolls back unless commit() was called. */
class Transaction {
public:
    explicit Transaction(sqlite3 *connection);
    ~Transaction();
    Transaction(const Transaction &) = delete;
    Transaction &operator=(const Transaction &) = delete;
    void commit();

private:
    sqlite3 *connection_;
    bool open_ = true;
};

/** Runs SQL that has no parameters and no result. */
void execute(sqlite3 *connection, const char *sql);

}  // namespace parking

#endif
