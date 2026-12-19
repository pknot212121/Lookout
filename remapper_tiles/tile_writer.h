#pragma once
#include <cstdint>
#include <iostream>
#include <sqlite3.h>
#include <vector>

class TileWriter
{
    public:

    TileWriter() {}

    bool init(const char* path)
    {
        const char* sql =
            "PRAGMA journal_mode = OFF;"
            "PRAGMA synchronous = OFF;"
            "CREATE TABLE metadata (name TEXT, value TEXT);"
            "CREATE TABLE tiles (zoom_level INTEGER, tile_column INTEGER, "
            "tile_row INTEGER, tile_data BLOB);";

        if (sqlite3_open_v2(path, &db, SQLITE_OPEN_CREATE | SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK ||
            !exec(sql))
        {
            std::cerr << "SQLITE INIT ERROR: " << sqlite3_errmsg(db) << '\n';
            return false;
        }

        exec("BEGIN;");

        const char* insertSql = 
            "INSERT INTO tiles (zoom_level, tile_column, tile_row, tile_data) VALUES (?1, ?2, ?3, ?4);";
        if (sqlite3_prepare_v2(db, insertSql, -1, &stmt, nullptr) == SQLITE_ERROR)
        {
            std::cerr << "SQLITE INSERT PREPARE ERROR: " << sqlite3_errmsg(db) << '\n';
            return false;
        }
        return true;
    }

    ~TileWriter() { close(); };

    bool exec(const char* sql)
    {
        char* err = nullptr;
        if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK)
        {
            std::cerr << "sqlite: " << err << '\n';
            sqlite3_free(err);
            return false;
        }
        return true;
    }

    bool write(int z, int tx, int ty, const std::vector<uint8_t>& data)
    {
        if (saveCounter > 0 && saveCounter % 1000 == 0)
        {
            exec("COMMIT; BEGIN;");
            std::cout << "[TileWriter] " << saveCounter << " images saved\n";
        }

        sqlite3_bind_int(stmt, 1, z);
        sqlite3_bind_int(stmt, 2, tx);
        sqlite3_bind_int(stmt, 3, (1 << z) - 1 - ty);
        sqlite3_bind_blob(stmt, 4, data.data(), (int)data.size(), SQLITE_STATIC);

        if (sqlite3_step(stmt) != SQLITE_DONE)
        {
            std::cerr << "Step failed: " << saveCounter << '\n'; 
            return false;
        }

        sqlite3_reset(stmt);
        saveCounter++;
        return true;
    }

    void finish()
    {
        const char* sql = 
        "COMMIT;"
        "INSERT INTO metadata VALUES ('name', '...'), ('format', 'jpg'), ('minzoom', '0'), ('maxzoom', '10');"
        "CREATE UNIQUE INDEX tile_index ON tiles (zoom_level, tile_column, tile_row);";
        exec(sql);
    }

    private:

    sqlite3* db = nullptr;
    sqlite3_stmt* stmt = nullptr;
    uint64_t saveCounter = 0;

    void close()
    {
        sqlite3_finalize(stmt);
        sqlite3_close(db);
    }
};