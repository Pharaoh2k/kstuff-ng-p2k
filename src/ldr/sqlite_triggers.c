#include <stdio.h>
#include <sqlite3.h>

static int patch_app_db_tables(sqlite3* db, char* errbuf, size_t errbuf_size)
{
    char** tables = NULL;
    int rows = 0;
    int columns = 0;
    int result = sqlite3_get_table(db,
        "select name from sqlite_master where type='table' "
        "and name glob 'tbl_iconinfo_*';", &tables, &rows, &columns, NULL);
    if(result != SQLITE_OK)
        return result;
    if(rows == 0)
    {
        sqlite3_free_table(tables);
        return SQLITE_OK;
    }

    result = sqlite3_exec(db, "begin immediate;", NULL, NULL, NULL);
    if(result == SQLITE_OK)
    {
        for(int i = 1; i <= rows && result == SQLITE_OK; i++)
        {
            const char* name = tables[i];
            char* sql = sqlite3_mprintf(
                "create trigger if not exists \"trig_update_drm_%w\" "
                "after update of appDrmType on \"%w\" "
                "when new.appDrmType=1 begin update \"%w\" "
                "set appDrmType=5 where titleId=new.titleId; end;"
                "create trigger if not exists \"trig_insert_drm_%w\" "
                "after insert on \"%w\" when new.appDrmType=1 begin "
                "update \"%w\" set appDrmType=5 where titleId=new.titleId; end;"
                "update \"%w\" set appDrmType=5 where appDrmType=1;",
                name, name, name, name, name, name, name);
            result = sql ? sqlite3_exec(db, sql, NULL, NULL, NULL) : SQLITE_NOMEM;
            sqlite3_free(sql);
        }
        if(result == SQLITE_OK)
            result = sqlite3_exec(db, "commit;", NULL, NULL, NULL);
        if(result != SQLITE_OK)
        {
            if(errbuf && errbuf_size)
                snprintf(errbuf, errbuf_size, "%s",
                         result == SQLITE_NOMEM ? "out of memory"
                                                : sqlite3_errmsg(db));
            if(!sqlite3_get_autocommit(db))
                (void)sqlite3_exec(db, "rollback;", NULL, NULL, NULL);
        }
    }
    sqlite3_free_table(tables);
    return result;
}

int patch_app_db(void)
{
    sqlite3* db = NULL;
    char errbuf[256] = {0};
    int result = sqlite3_open_v2("/system_data/priv/mms/app.db", &db,
                               SQLITE_OPEN_READWRITE, NULL);
    if(result == SQLITE_OK)
    {
        (void)sqlite3_busy_timeout(db, 5000);
        result = patch_app_db_tables(db, errbuf, sizeof(errbuf));
    }
    if(result != SQLITE_OK)
        fprintf(stderr, "app.db patch failed (SQLite %d): %s\n", result,
                errbuf[0] ? errbuf
                : (db ? sqlite3_errmsg(db) : "cannot allocate database handle"));
    int close_result = sqlite3_close(db);
    return result == SQLITE_OK && close_result == SQLITE_OK ? 0 : -1;
}
