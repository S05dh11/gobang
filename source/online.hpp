//在线用户管理模块：拒绝同一用户的重复大厅或房间连接

#ifndef __M_ONLINE_H__
#define __M_ONLINE_H__


#include "util.hpp"
#include <mutex>
#include <unordered_map>



class online_manager{
    private:
        std::mutex _mutex;
        //使用哈希，分别为key-id，val-服务器保存客户端的连接对象
        std::unordered_map<uint64_t, wsserver_t::connection_ptr> _hall_user; //建立大厅用户与通信连接关系
        std::unordered_map<uint64_t, wsserver_t::connection_ptr> _room_user; //建立房间用户与通信连接关系

    public:
        //websoket连接建立时才会 加入 游戏大厅 & 游戏房间在线用户管理
        bool enter_game_hall(uint64_t uid, wsserver_t::connection_ptr &conn)
        {
            std::unique_lock<std::mutex> local(_mutex);
            //使用 emplace 的返回值拒绝同一用户的重复连接
            return _hall_user.emplace(uid, conn).second;
        }
        bool enter_game_room(uint64_t uid, wsserver_t::connection_ptr &conn)
        {
            std::unique_lock<std::mutex> local(_mutex);
            //使用 emplace 的返回值拒绝同一用户的重复连接
            return _room_user.emplace(uid, conn).second;
        }

        //websoket连接断开时才会 移除 游戏大厅 & 游戏房间在线用户管理
        //传入 conn 时：仅当记录中的连接就是当前断开的连接才移除，返回是否真正移除
        //这样旧连接延迟到达的断开事件，不会误删用户的新连接（顶号接管后的新连接）
        bool exit_game_hall(uint64_t uid, const wsserver_t::connection_ptr &conn = wsserver_t::connection_ptr())
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _hall_user.find(uid);
            if(it == _hall_user.end())
            {
                return false;
            }
            //conn 非空且与记录不一致：该连接已被新连接接管，忽略这次旧的断开事件
            if(conn.get() != nullptr && it->second != conn)
            {
                return false;
            }
            _hall_user.erase(it);
            return true;
        }
        bool exit_game_room(uint64_t uid, const wsserver_t::connection_ptr &conn = wsserver_t::connection_ptr())
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _room_user.find(uid);
            if(it == _room_user.end())
            {
                return false;
            }
            if(conn.get() != nullptr && it->second != conn)
            {
                return false;
            }
            _room_user.erase(it);
            return true;
        }

        //判断当前制定用户是否在 大厅/房间
        bool is_in_hall(uint64_t uid)
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _hall_user.find(uid);
            if(it == _hall_user.end())
            {
                return false;
            }
            return true;
        }
        bool is_in_room(uint64_t uid)
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _room_user.find(uid);
            if(it == _room_user.end())
            {
                return false;
            }
            return true;
        }

        //通过用户ID在 大厅/房间 用户管理中获取对应的通信连接
        wsserver_t::connection_ptr get_conn_from_hall(uint64_t uid)
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _hall_user.find(uid);
            if(it == _hall_user.end())
            {
                return wsserver_t::connection_ptr();
            }
            return it->second;
        }
        wsserver_t::connection_ptr get_conn_from_room(uint64_t uid)
        {
            std::unique_lock<std::mutex> local(_mutex);
            auto it = _room_user.find(uid);
            if(it == _room_user.end())
            {
                return wsserver_t::connection_ptr();
            }
            return it->second;
        }
};


#endif
