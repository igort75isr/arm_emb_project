/**
 * @file sqlite_handle.cpp
 * @brief Implementation of the SQLite owners.
 */
#include "sqlite_handle.hpp"

namespace parking {
namespace {

constexpr int kWholeText = -1;

}  // namespace

Statement::Statement(sqlite3 *connection, const char *sql) : connection_(connection)
{
    sqlite3_stmt *statement = nullptr;
    check(sqlite3_prepare_v2(connection, sql, kWholeText, &statement, nullptr));
    statement_.reset(statement);
}

Statement &Statement::bind(int64_t value)
{
    return check(sqlite3_bind_int64(statement_.get(), next_parameter_++, value));
}

Statement &Statement::bind(double value)
{
    return check(sqlite3_bind_double(statement_.get(), next_parameter_++, value));
}

Statement &Statement::bind(const std::string &value)
{
    return check(sqlite3_bind_text(statement_.get(), next_parameter_++, value.c_str(),
                                   kWholeText, SQLITE_TRANSIENT));
}

Statement &Statement::bind_null()
{
    return check(sqlite3_bind_null(statement_.get(), next_parameter_++));
}

bool Statement::step()
{
    const int result = sqlite3_step(statement_.get());
    if (result != SQLITE_ROW && result != SQLITE_DONE) {
        throw DatabaseError(sqlite3_errmsg(connection_));
    }
    return result == SQLITE_ROW;
}

int64_t Statement::integer(int column) const
{
    return sqlite3_column_int64(statement_.get(), column);
}

double Statement::real(int column) const
{
    return sqlite3_column_double(statement_.get(), column);
}

std::string Statement::text(int column) const
{
    const auto *value = sqlite3_column_text(statement_.get(), column);
    return value == nullptr ? "" : reinterpret_cast<const char *>(value);
}

Statement &Statement::check(int result)
{
    if (result != SQLITE_OK) {
        throw DatabaseError(sqlite3_errmsg(connection_));
    }
    return *this;
}

Transaction::Transaction(sqlite3 *connection) : connection_(connection)
{
    execute(connection_, "BEGIN IMMEDIATE");
}

Transaction::~Transaction()
{
    if (open_) {
        sqlite3_exec(connection_, "ROLLBACK", nullptr, nullptr, nullptr);
    }
}

void Transaction::commit()
{
    execute(connection_, "COMMIT");
    open_ = false;
}

void execute(sqlite3 *connection, const char *sql)
{
    if (sqlite3_exec(connection, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
        throw DatabaseError(sqlite3_errmsg(connection));
    }
}

}  // namespace parking
