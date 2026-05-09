//日志宏实现模块

//防止头文件被重复包含
#ifndef __M_LOGGER_H__
#define __M_LOGGER_H__
//引入需要头文件
#include <stdio.h>
#include <time.h>

//日志等级 普通 调试 错误
#define INF 0
#define DBG 1
#define ERR 2
// 默认打印 INF 及以上等级
#define DEFAULT_LOG_LEVEL INF 

// 辅助宏：数字等级 → 字符串 INF/DBG/ERR
#define LEVEL_STRING(level) (level == INF ? "INF" : level == DBG ? "DBG" : "ERR")

//日志打印宏
#define LOG(level, format, ...) do{\
    if(DEFAULT_LOG_LEVEL > level) break;\
    time_t t = time(NULL);\
    struct tm *lt = localtime(&t);\
    char buf[32] = {0};\
    strftime(buf, 31, "%H:%M:%S", lt);\
    fprintf(stdout, "[%s %s %s:%d] " format "\n", LEVEL_STRING(level), buf, __FILE__, __LINE__, ##__VA_ARGS__);\
}while(0)

#define ILOG(format, ...) LOG(INF, format, ##__VA_ARGS__)
#define DLOG(format, ...) LOG(DBG, format, ##__VA_ARGS__)
#define ELOG(format, ...) LOG(ERR, format, ##__VA_ARGS__)


#endif