//程序入口：从环境变量读取数据库配置并启动五子棋服务器
#include "room.hpp"
#include "util.hpp"
#include "online.hpp"
#include "session.hpp"
#include "matcher.hpp"
#include "server.hpp"
#include <cstdlib>

//读取测试和启动配置，避免在源码中保存数据库口令
static const char *config_value(const char *name, const char *fallback = "")
{
    const char *value = std::getenv(name);
    return value == nullptr ? fallback : value;
}


void mysql_test()
{
    MYSQL *mysql = mysql_util::mysql_create(config_value("GOBANG_DB_HOST", "127.0.0.1"),
                                            config_value("GOBANG_DB_USER"),
                                            config_value("GOBANG_DB_PASS"),
                                            config_value("GOBANG_DB_NAME", "gobang"), 3306);
    const char *sql = "insert into stu values(null, '小明', 18, 53, 68, 87);";

    bool ret = mysql_util::mysql_exec(mysql,sql);
    if(ret == false){
        return;
    }
    mysql_util::mysql_destroy(mysql);
}

void json_test()
{
    Json::Value root;
    std::string body;
    root["姓名"] = "小明";
    root["年龄"] = 18;
    root["成绩"].append(98);
    root["成绩"].append(97.5);
    root["成绩"].append(88.5);

    json_util::serialize(root,body);

    DLOG("%s", body.c_str());

    Json::Value val;
    json_util::unserialize(body,val);
     std::cout << "姓名：" << val["姓名"].asCString() << std::endl;
    std::cout << "年龄: " << val["年龄"].asInt() << std::endl;
    int sz = val["成绩"].size();
    for(int i = 0; i < sz; i++)
    {
        std::cout << "成绩：" << val["成绩"][i].asFloat() <<std::endl;
    }


}

void string_test()
{
    std::string str = "123,234,,,345,456";
    std::vector<std::string> arry;
    string_util::split(str, "," ,arry);
    for(auto s : arry)
    {
        DLOG("%s", s.c_str());
    }
}

void file_test()
{
    std::string filename = "./makefile";
    std::string body;
    file_util::read(filename,body);

    std::cout << body << std::endl;
}

void db_test()
{
    user_table ut(config_value("GOBANG_DB_HOST", "127.0.0.1"),
                  config_value("GOBANG_DB_USER"), config_value("GOBANG_DB_PASS"),
                  config_value("GOBANG_DB_NAME", "gobang"), 3306);
    Json::Value user;
    //user["username"] = "熊大";
    //user["password"] = "123123";
    //ut.insert(user);
    bool ret = ut.lose(1);
    //std::string body;
    //json_util::serialize(user,body);
    //std::cout << body << std::endl;
}

void online_test()
{
    online_manager om;
    wsserver_t::connection_ptr conn;
    uint64_t uid = 2;
    om.enter_game_hall(uid,conn);
    if(om.is_in_hall(uid))
    {
        DLOG("IN GAME HALL");
    }
    else{
        DLOG("NOT IN GAME HALL");
    }

    om.exit_game_hall(uid);
     if(om.is_in_hall(uid))
    {
        DLOG("IN GAME HALL");
    }
    else{
        DLOG("NOT IN GAME HALL");
    }
}



int main()
{   
    //数据库敏感配置从环境变量读取，避免把 root 密码提交到源码仓库
    const char *host = std::getenv("GOBANG_DB_HOST");
    const char *user = std::getenv("GOBANG_DB_USER");
    const char *pass = std::getenv("GOBANG_DB_PASS");
    const char *dbname = std::getenv("GOBANG_DB_NAME");
    if(host == nullptr) { host = "127.0.0.1"; }
    if(user == nullptr || pass == nullptr || dbname == nullptr)
    {
        ELOG("请设置 GOBANG_DB_USER、GOBANG_DB_PASS、GOBANG_DB_NAME 环境变量");
        return 1;
    }
    // 创建五子棋服务器
    gobang_server srv(host, user, pass, dbname, 3306);
    
    // 启动服务器，监听 8888 端口
    srv.start(8888);

    return 0;
}
