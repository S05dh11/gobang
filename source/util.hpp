//工具类实现模块

//头文件保护
#ifndef __M_UTIL_H__
#define __M_UTIL_H__



//必要头文件
#include "logger.hpp"

#include <iostream>
#include <mysql/mysql.h>
#include <string>
#include <sstream>
#include <fstream>
#include <memory>
#include <vector>
#include <jsoncpp/json/json.h>

#include <websocketpp/server.hpp>                 //引入 WebSocket 服务器的核心功能
#include <websocketpp/config/asio_no_tls.hpp>     //引入【非加密、异步】WebSocket 配置

typedef websocketpp::server<websocketpp::config::asio> wsserver_t;

//创建工具类

class mysql_util{
    public:
    //创建并初始化连接MYSQL
        static MYSQL *mysql_create(
        const std::string &host,       //主机地址
        const std::string &username,   //用户名
        const std::string &password,   //用户密码
        const std::string &dbname,     //需要连接的数据库名
        uint16_t port = 3306         /*默认端口*/) 
        {
        //1. 初始化句柄
            MYSQL *mysql = mysql_init(NULL);
            if(mysql == NULL)
            {
                ELOG("mysql init failed");
                return NULL;
            }
        //2. 连接服务器 MYSQL *mysql_real_connect(mysql, host, user, pass, dbname, port, unix_socket, flag);
            if(mysql_real_connect(mysql, host.c_str(), username.c_str(), password.c_str(), dbname.c_str(), port, NULL, 0) == NULL)
            {
                ELOG("connect mysql server failed:%s", mysql_error(mysql));
                mysql_close(mysql);
                return NULL;
            }
        //3. 设置客户端字符集
            if(mysql_set_character_set(mysql, "utf8") != 0)
            {
                ELOG("set client character failed:%s", mysql_error(mysql));
                mysql_close(mysql);
                return NULL;
            }
        return mysql;
        }

    //执行SQL语句
        static bool mysql_exec(MYSQL *mysql, const std::string &sql)
        {
            //数据库连接失效时直接返回，避免对空指针调用 MySQL API
            if(mysql == NULL || sql.empty())
            {
                ELOG("mysql query skipped: invalid connection or empty sql");
                return false;
            }
            int ret = mysql_query(mysql, sql.c_str());
            if(ret != 0)
            {
                //日志不输出完整 SQL，避免把密码等用户输入写入日志
                ELOG("mysql query failed:%s",mysql_error(mysql));
                return false;
            }
            return true;
        }
    //销毁关闭连接
        static void mysql_destroy(MYSQL* mysql)
        {
            if(mysql != NULL)
            {
                mysql_close(mysql);
            }
            return;
        }
    };

class json_util{
    public:
        static bool serialize(const Json::Value &root, std::string &str) //把一个 JSON 数据(root) → 变成一段字符串(放到str里)
        {
            //实例化一个StreamWriteBuilder工厂类对象
            Json::StreamWriterBuilder swb;

            swb["emitUTF8"] = true;

            //通过StreamWriterBuilder工厂类对象生产一个StreamWriter对象,使用智能指针（工厂生成写入器）
            std::unique_ptr<Json::StreamWriter> sw(swb.newStreamWriter());
                            /*步骤1：工厂创建写入器，返回原始指针
                            Json::StreamWriter* raw_ptr = swb.newStreamWriter();
                            步骤2：用原始指针构造智能指针
                            std::unique_ptr<Json::StreamWriter> sw(raw_ptr);
                            等价于
                            std::unique_ptr<Json::StreamWriter> sw(swb.newStreamWriter()); */
                            
            std::stringstream ss;                 //用写入器将 JSON 对象 写入流 stringstream
            int ret = sw->write(root, &ss);
            if(ret != 0)
            {
                ELOG("Json serialize failed!");
                return false;
            }
            str = ss.str();                       //从 stringstream 对象 ss 中提取出内部的字符串，并赋值给 str。
            return true;
        }

        static bool unserialize(const std::string &str, Json::Value &root)
        {
            //实例化一个CharReadBuilder工厂类对象
            Json::CharReaderBuilder crb;
            //使用CharReadBuilder工厂类生产一个CharReader对象
            std::unique_ptr<Json::CharReader> cr(crb.newCharReader());
            //定义一个Json::Value对象储存解析后的数据
            std::string err;
            bool ret = cr->parse(str.c_str(), str.c_str() + str.size(), &root, &err);
            if (ret == false)
            {
                ELOG("json unserialize failed: %s", err.c_str());
                return false;
            }
            return true;
        }
};

class string_util{
    public:
        static int split(const std::string &src,             //字符串
                         const std::string &sep,             //分隔符
                         std::vector<std::string> &res)      //结果
        {
            if(src.empty() || sep.empty()) { return 0; }
            size_t pos, idx = 0;                             //pos查找到分隔符位置，idx查找起始位置
            while(idx < src.size())
            {
                pos = src.find(sep,idx);                     //find(要找的内容，从哪里找)
                if(pos == std::string::npos)
                {
                    //没找到，把从 idx 到字符串末尾的所有内容，直接放进结果
                    res.push_back(src.substr(idx));
                    break;
                }
                if(pos == idx) 
                {
                    //分隔符和当前位置重合
                    idx += sep.size();
                    continue;
                }
                //正常分割
                res.push_back(src.substr(idx, pos - idx));
                idx = pos + sep.size();
            }
            return res.size();
        }
};

class file_util{
    public:
        static bool read(const std::string &filename, std::string &body) //读取文件到body中
        {
            //打开文件
            std::ifstream ifs(filename, std::ios::binary);               //以二进制的方式打开文件
            if(ifs.is_open() == false)
            {
                ELOG("%s file open failed!", filename.c_str());
                return false;
            }

            //获取文件大小
            size_t fsize = 0;
            ifs.seekg(0, std::ios::end);  //文件指针移动到末尾
            fsize = ifs.tellg();          //获取当前指针的位置，因为已经在末尾，所以读取的整个文件大小
            ifs.seekg(0, std::ios::beg);  //把文件指针移回开头，准备读取
            body.resize(fsize);           //分配空间

            //将文件所有数据读取出来；
            // 且C++11 及以后版本中，std::string 的内部数据是连续存储的，
            // 并且 &body[0] 可以获取指向内部字符数组的指针。 
            //空文件没有可写入的首地址，只有在有内容时才读取
            if(fsize > 0) { ifs.read(&body[0], fsize); }    //read(目标地址， 读取字节数)
            if(ifs.good() == false)
            {
                ELOG("read %s file content failed!", filename.c_str());
                ifs.close();
                return false;
            }
            //关闭文件
            return true;
            
        }
};

#endif
