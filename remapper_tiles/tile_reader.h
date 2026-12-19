#pragma once
#include <cstdint>
#include <iostream>
#include <sqlite3.h>
#include <vector>

enum class ReadResult { Ok, Missing, Error };

class TileReader
{
    public:

    TileReader(const char* path)
    {
        const char* sql = 
            "SELECT tile_data FROM tiles "
            "WHERE zoom_level=?1 AND tile_column=?2 AND tile_row=?3";
        if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READONLY | SQLITE_OPEN_NOMUTEX, nullptr) != SQLITE_OK ||
            sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK)
        {
            std::cerr << "SQLITE INIT ERROR: " << sqlite3_errmsg(db) << '\n';
            close();
        }
    }

    ~TileReader() { close(); };

    ReadResult read(int z, int x, int y, std::vector<uint8_t>& out)
    {
        sqlite3_bind_int(stmt, 1, z);
        sqlite3_bind_int(stmt, 2, x);
        sqlite3_bind_int(stmt, 3, (1 << z) - 1 - y);

        int rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW)
        {
            auto p = static_cast<const uint8_t*>(sqlite3_column_blob(stmt, 0));
            int n = sqlite3_column_bytes(stmt, 0);
            out.assign(p, p+n);
        }
        sqlite3_reset(stmt);
        if (rc == SQLITE_ROW)
        {
            return ReadResult::Ok;
        }

        if (rc == SQLITE_DONE)
        {
            //std::cerr << "Brak kafelka\n";
            return ReadResult::Missing;
        }
        std::cerr << "Błąd\n";
        return ReadResult::Error;
    }


    private:

    sqlite3* db = nullptr;
    sqlite3_stmt* stmt = nullptr;

    void close()
    {
        sqlite3_finalize(stmt);
        stmt = nullptr;
        sqlite3_close(db);
        db = nullptr;
    }
};