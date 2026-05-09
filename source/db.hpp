//数据库数据管理模块

#ifndef __M_DB_H__
#define __M_DB_H__

#include "util.hpp"
#include <mutex>
#include <cassert>

class user_table{
    private:
        MYSQL *_mysql;        //mysql操作句柄
        std::mutex _mutex;   //互斥锁保护数据库访问操作
    public:
        user_table(
            const std::string &host,       //主机地址
            const std::string &username,   //用户名
            const std::string &password,   //用户密码
            const std::string &dbname,     //需要连接的数据库名
            uint16_t port = 3306 )
        {
            _mysql = mysql_util::mysql_create(host, username, password, dbname, port);
            assert(_mysql != NULL);
        }
        ~user_table()
        {
            mysql_util::mysql_destroy(_mysql);
            _mysql = NULL;
        }

        //注册时新增用户
        bool insert(Json::Value &user)
        {
            //插入用户的 SQL 命令模板
    #define INSERT_USER "insert into user values(null, '%s', MD5('%s'), 1000, 0, 0);"

            if(user["username"].isNull() || user["password"].isNull())
            {
                DLOG("INPUT PASSWORD OR USERNAME");
                return false;
            }
            //拼好后存到 sql 字符数组里
            char sql[4096] = {0};
            sprintf(sql, INSERT_USER, user["username"].asCString(), user["password"].asCString());
            //放到数据库去执行拼好的这句话
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false)
            {
                DLOG("insert user info failed!!\n");
                return false;
            }
            return true;
        }

         //登录验证，返回详细用户信息
        bool login(Json::Value &user)
        {
            //以用户名和密码共同作为查询过滤条件
    #define LOGIN_USER "select id, score, total_count, win_count from user where username='%s' and password=MD5('%s');"
            char sql[4096] = {0};
            sprintf(sql, LOGIN_USER, user["username"].asCString(), user["password"].asCString());

            MYSQL_RES *res = NULL;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                //放到数据库去执行拼好的这句话
                bool ret = mysql_util::mysql_exec(_mysql, sql);
                if(ret == false)
                {
                    DLOG(" user login failed!!\n");
                    return false;
                }
                //按理说要么有数据，要么没数据，就算有数据也只能有一条
                res = mysql_store_result(_mysql);
                if(res == NULL)
                {
                    DLOG("have no login user info!!");
                    return false;
                }
            }
        
            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                return false;
            }
            MYSQL_ROW row = mysql_fetch_row(res);
            user["id"] = std::stol(row[0]);
            user["score"] = std::stol(row[1]);
            user["total_count"] = std::stol(row[2]);
            user["win_count"] = std::stol(row[3]);
            mysql_free_result(res);
            return true;
        }

        //通过用户名获取用户信息
        bool select_by_name(const std::string &name, Json::Value &user)
        {
    #define USER_BY_NAME "select id, score, total_count, win_count from user where username='%s';"
            char sql[4096] = {0};
            sprintf(sql, USER_BY_NAME,name.c_str());
            //放到数据库去执行拼好的这句话
            MYSQL_RES *res = NULL;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                bool ret = mysql_util::mysql_exec(_mysql, sql);
                if(ret == false)
                {
                    DLOG(" get user by name failed!!\n");
                    return false;
                }
                //按理说要么有数据，要么没数据，就算有数据也只能有一条
                res = mysql_store_result(_mysql);
                if(res == NULL)
                {
                    DLOG("have no user info!!");
                    return false;
                }
            }

            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                return false;
            }
            MYSQL_ROW row = mysql_fetch_row(res);
            user["id"] = std::stol(row[0]);
            user["username"] = name;
            user["score"] = std::stol(row[1]);
            user["total_count"] = std::stol(row[2]);
            user["win_count"] = std::stol(row[3]);
            mysql_free_result(res);
            return true;
        }

        //通过用户id获取用户信息
        bool select_by_id(uint16_t id, Json::Value &user)
        {
    #define USER_BY_ID "select username, score, total_count, win_count from user where id='%d';"
            char sql[4096] = {0};
            sprintf(sql, USER_BY_ID, id);
            //放到数据库去执行拼好的这句话
            MYSQL_RES *res = NULL;
            {
                std::unique_lock<std::mutex> lock(_mutex);
                bool ret = mysql_util::mysql_exec(_mysql, sql);
                if(ret == false)
                {
                    DLOG(" get user by id failed!!\n");
                    return false;
                }
                //按理说要么有数据，要么没数据，就算有数据也只能有一条
                res = mysql_store_result(_mysql);
                if(res == NULL)
                {
                    DLOG("have no user info!!");
                    return false;
                }
            }
            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                return false;
            }
            MYSQL_ROW row = mysql_fetch_row(res);
            user["id"] = id;
            user["username"] = row[0];
            user["score"] = std::stol(row[1]);
            user["total_count"] = std::stol(row[2]);
            user["win_count"] = std::stol(row[3]);
            mysql_free_result(res);
            return true;
        }
        
        //胜利时天梯分数增加30，战斗场次增加1，胜场增加1
        bool win(uint16_t id)
        {
    #define USER_WIN "update user set score=score+30, total_count=total_count+1, win_count=win_count+1 where id=%d;"
            char sql[4096] = {0};
            sprintf(sql, USER_WIN, id);
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false)
            {
                DLOG("updata win user info failed!\n");
                return false;
            }
            return true;
        }

        //失败时天梯分数减少，战斗场次增加，胜场不变
        bool lose(uint16_t id)
        {
    #define USER_LOSE "update user set score=score-30, total_count=total_count+1 where id=%d;"
            char sql[4096] = {0};
            sprintf(sql, USER_LOSE, id);
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false)
            {
                DLOG("updata lose user info failed!\n");
                return false;
            }
            return true;
        }
};


#endif