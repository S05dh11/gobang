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
    private:
        //使用 MySQL 转义函数处理用户输入，避免直接拼接造成 SQL 注入和缓冲区溢出
        std::string escape(const std::string &value)
        {
            std::vector<char> buffer(value.size() * 2 + 1);
            unsigned long len = mysql_real_escape_string(_mysql, buffer.data(), value.c_str(), value.size());
            return std::string(buffer.data(), len);
        }

        bool valid_login_input(const Json::Value &user)
        {
            return user["username"].isString() && user["password"].isString() &&
                   !user["username"].asString().empty() &&
                   user["username"].asString().size() <= 32 &&
                   !user["password"].asString().empty() &&
                   user["password"].asString().size() <= 128;
        }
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

            //注册输入必须是非空字符串，并限制长度，避免异常请求进入数据库层
            if(!valid_login_input(user))
            {
                DLOG("INPUT PASSWORD OR USERNAME");
                return false;
            }
            std::unique_lock<std::mutex> lock(_mutex);
            std::string username = escape(user["username"].asString());
            std::string password = escape(user["password"].asString());
            //使用 SHA-256 替代 MD5，避免继续生成容易碰撞的弱密码摘要
            std::string sql = "insert into user values(null, '" + username + "', SHA2('" + password + "', 256), 1000, 0, 0);";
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
            if(!valid_login_input(user)) { return false; }
            std::unique_lock<std::mutex> lock(_mutex);
            std::string username = escape(user["username"].asString());
            std::string password = escape(user["password"].asString());
            std::string sql = "select id, score, total_count, win_count from user where username='" + username + "' and password=SHA2('" + password + "', 256);";

            MYSQL_RES *res = NULL;
            //放到数据库去执行拼好的这句话，并在同一把锁内消费结果集
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false) { DLOG(" user login failed!!\n"); return false; }
            res = mysql_store_result(_mysql);
            if(res == NULL) { DLOG("have no login user info!!"); return false; }
        
            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                mysql_free_result(res);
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
            if(name.empty() || name.size() > 32) { return false; }
            std::unique_lock<std::mutex> lock(_mutex);
            std::string sql = "select id, score, total_count, win_count from user where username='" + escape(name) + "';";
            //放到数据库去执行拼好的这句话
            MYSQL_RES *res = NULL;
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false) { DLOG(" get user by name failed!!\n"); return false; }
            res = mysql_store_result(_mysql);
            if(res == NULL) { DLOG("have no user info!!"); return false; }

            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                mysql_free_result(res);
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
        bool select_by_id(uint64_t id, Json::Value &user)
        {
    #define USER_BY_ID "select username, score, total_count, win_count from user where id='%d';"
            std::unique_lock<std::mutex> lock(_mutex);
            std::string sql = "select username, score, total_count, win_count from user where id=" + std::to_string(id) + ";";
            //放到数据库去执行拼好的这句话
            MYSQL_RES *res = NULL;
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false) { DLOG(" get user by id failed!!\n"); return false; }
            res = mysql_store_result(_mysql);
            if(res == NULL) { DLOG("have no user info!!"); return false; }
            int row_num = mysql_num_rows(res);
            if(row_num != 1)
            {
                DLOG("the user information queried is not unique!!");
                mysql_free_result(res);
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
        bool win(uint64_t id)
        {
    #define USER_WIN "update user set score=score+30, total_count=total_count+1, win_count=win_count+1 where id=%d;"
            //更新操作也必须使用同一把锁，MYSQL 连接句柄不能被并发使用
            std::unique_lock<std::mutex> lock(_mutex);
            std::string sql = "update user set score=score+30, total_count=total_count+1, win_count=win_count+1 where id=" + std::to_string(id) + ";";
            bool ret = mysql_util::mysql_exec(_mysql, sql);
            if(ret == false)
            {
                DLOG("updata win user info failed!\n");
                return false;
            }
            return true;
        }

        //失败时天梯分数减少，战斗场次增加，胜场不变
        bool lose(uint64_t id)
        {
    #define USER_LOSE "update user set score=score-30, total_count=total_count+1 where id=%d;"
            //更新操作也必须使用同一把锁，MYSQL 连接句柄不能被并发使用
            std::unique_lock<std::mutex> lock(_mutex);
            std::string sql = "update user set score=score-30, total_count=total_count+1 where id=" + std::to_string(id) + ";";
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
