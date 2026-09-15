//游戏房间板块设计：校验玩家身份、回合和棋盘坐标


#ifndef __M_ROOM_H__
#define __M_ROOM_H__

#include "util.hpp"
#include "online.hpp"
#include "db.hpp"
#include <mutex>

typedef enum {
            GAME_START,
            GAME_OVER
}room_status;

#define BOARD_ROW 15
#define BOARD_COL 15
#define CHESS_WHITE 1
#define CHESS_BLACK 2

class room{
    private:
        uint64_t _room_id;
        room_status _status;
        int _player_count;
        uint64_t _white_id;
        uint64_t _black_id;
        uint64_t _turn_uid;
        user_table *_tb_user;
        online_manager *_online_user;
        std::vector<std::vector<int>> _board;
        std::mutex _mutex;
    private:
        bool five(int row, int col, int row_off, int col_off, int color)
        {
            int count = 1;
            int search_row = row + row_off;
            int search_col = col + col_off;
            while(search_row >= 0 && search_row < BOARD_ROW &&
                  search_col >= 0 && search_col < BOARD_COL &&
                  _board[search_row][search_col] == color)
            {
                //同色棋子数++
                count++; 
                //更新检索位置
                search_row += row_off;
                search_col += col_off;

            }
            //检索位置继续向前偏移
            search_row = row - row_off;
            search_col = col - col_off;
            while(search_row >= 0 && search_row < BOARD_ROW &&
                  search_col >= 0 && search_col < BOARD_COL &&
                  _board[search_row][search_col] == color)
            {
                //同色棋子数++
                count++; 
                //更新检索位置
                search_row -= row_off;
                search_col -= col_off;

            }
            return (count >= 5);
        }

        uint64_t check_win(int row, int col, int color)
        {
            //横，纵，正斜，反斜四个方向是否五星连珠;
            if (
                five(row, col, 0, 1, color)    || // 横行
                five(row, col, 1, 0, color)    || // 纵列
                five(row, col, -1, 1, color)   || // 正斜
                five(row, col, -1, -1, color))    // 反斜
            {
                return color == CHESS_WHITE ? _white_id : _black_id;
            }
            //返回胜利玩家的ID，没有胜利的人返回0
            return 0;
        }

    public:
        room(uint64_t room_id, user_table *tb_user, online_manager *online_user):
            _room_id(room_id),
            _status(GAME_START),
            _player_count(0),
            _white_id(0),
            _black_id(0),
            _turn_uid(0),
            _tb_user(tb_user),
            _online_user(online_user),
            _board(BOARD_ROW, std::vector<int>(BOARD_COL, 0))
        {
            DLOG("%lu 房间创建成功！", _room_id);
        }
        ~room()
        {
            DLOG("%lu 房间销毁成功！", _room_id);
        }

        uint64_t id() {return _room_id;}
        room_status status() {return _status;}
        int player_count() {return _player_count;}
        void add_white_user(uint64_t uid) {_white_id = uid; _turn_uid = uid; _player_count++;}
        void add_black_user(uint64_t uid) {_black_id = uid; _player_count++;}
        uint64_t get_white_user() {return _white_id;}
        uint64_t get_black_user() {return _black_id;}


        /*处理下棋动作*/
        //校验真实用户、坐标和回合，防止客户端伪造身份或越界访问棋盘
        Json::Value handle_chess(Json::Value &req, uint64_t actor_uid)
        {
            Json::Value json_resp = req;

            //1. 判断房间中两个玩家是否都在线，任意一个不在线，另一方胜利
            int chess_row = req["row"].asInt();
            int chess_col = req["col"].asInt();
            uint64_t cur_uid = actor_uid;
            json_resp["uid"] = (Json::UInt64)actor_uid;
            json_resp["winner"] = (Json::UInt64)0;
            if(actor_uid != _white_id && actor_uid != _black_id)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "玩家不属于当前房间";
                return json_resp;
            }
            if(!req["row"].isInt() || !req["col"].isInt() ||
               chess_row < 0 || chess_row >= BOARD_ROW ||
               chess_col < 0 || chess_col >= BOARD_COL)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "棋盘坐标无效";
                return json_resp;
            }
            if(cur_uid != _turn_uid)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "还没有轮到该玩家走棋";
                return json_resp;
            }
            if(_online_user->is_in_room(_white_id) == false)
            {
                json_resp["result"] = true;
                json_resp["reason"] = "对方掉线，不战而胜";
                json_resp["winner"] =  _black_id;

                return json_resp;
            }
            if(_online_user->is_in_room(_black_id) == false)
            {
                json_resp["result"] = true;
                json_resp["reason"] = "对方掉线，不战而胜";
                json_resp["winner"] =  _white_id;

                return json_resp;
            }

            //2. 获取走棋位置，判断当前走棋是否合理（位置是否被占用）
            if(_board[chess_row][chess_col] != 0)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "当前位置已有棋子";
                return json_resp;
            }
            int cur_color = cur_uid == _white_id ? CHESS_WHITE : CHESS_BLACK;
            _board[chess_row][chess_col] = cur_color; 

            //3. 判断是否有玩家胜利（是否存在五星连珠）
            uint64_t winner_id = check_win(chess_row, chess_col, cur_color);
            if(winner_id != 0)
            { 
                json_resp["reason"] = "五星连珠，战无敌！";
                json_resp["winner"] =  winner_id;
            }
            _turn_uid = cur_uid == _white_id ? _black_id : _white_id;
                json_resp["result"] = true;
                return json_resp;
        }

        /*处理聊天动作*/
        //聊天消息使用真实用户 ID，并限制消息长度，避免伪造身份和超大请求
        Json::Value handle_chat(Json::Value &req, uint64_t actor_uid)
        {
            Json::Value json_resp = req;
            if(actor_uid != _white_id && actor_uid != _black_id)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "玩家不属于当前房间";
                return json_resp;
            }
            json_resp["uid"] = (Json::UInt64)actor_uid;

            //1. 检查消息是否包含敏感词
            std::string msg = req["message"].asString();
            if(!req["message"].isString() || msg.empty() || msg.size() > 512)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "聊天内容无效";
                return json_resp;
            }
            size_t pos = msg.find("垃圾");
            if(pos != std::string::npos)
            {
                json_resp["result"] = false;
                json_resp["reason"] = "消息包含敏感词！无法发送";
                return json_resp;
            }

            //2. 广播消息——返回消息
            json_resp["result"] = true;
            return json_resp;
        }
        
        /*处理玩家退出动作*/
        void handle_exit(uint64_t uid)
        {
            std::unique_lock<std::mutex> lock(_mutex);
            if(uid != _white_id && uid != _black_id)
            {
                return;
            }
            Json::Value json_resp;
            //下棋中退出，对方胜利
            //下棋结束后退出，正常退出
            if(_status == GAME_START)
            {
                //断线判负只结算一次，并同步更新双方战绩
                uint64_t winner_id = uid == _white_id ? _black_id : _white_id;
                json_resp["optype"] = "put_chess";
                json_resp["result"] = true;
                json_resp["reason"] = "对方掉线，不战而胜！";
                json_resp["room_id"] = _room_id;
                json_resp["uid"] = uid;
                json_resp["row"] = -1;
                json_resp["col"] = -1;
                json_resp["winner"] = winner_id;
                _tb_user->win(winner_id);
                _tb_user->lose(uid);
                _status = GAME_OVER;
            
            
                broadcast(json_resp);

            }
            //房间中玩家数量--
            if(_player_count > 0) { _player_count--; }
        }

        /*总的请求处理函数，在函数内部，区分请求类型，根据不同的请求调用不同的处理函数，得到响应进行广播*/
        //房间请求统一使用服务器解析出的 actor_uid，不信任客户端 uid 字段
        void handle_request(Json::Value &req, uint64_t actor_uid)
        {
            std::unique_lock<std::mutex> lock(_mutex);
            //请求字段必须完整，未知或畸形消息不能进入棋局处理流程
            if(!req.isObject() || !req["optype"].isString() || !req["room_id"].isUInt64())
            {
                Json::Value invalid_resp;
                invalid_resp["optype"] = "unknown";
                invalid_resp["result"] = false;
                invalid_resp["reason"] = "房间请求格式错误";
                return broadcast(invalid_resp);
            }
            //1. 校验房间号是否匹配
            Json::Value json_resp;
            uint64_t room_id = req["room_id"].asUInt64();
            if(room_id != _room_id)
            {
                json_resp["optype"] = req["optype"].asString();
                json_resp["result"] = false;
                json_resp["reason"] = "房间号不匹配";
                
                return broadcast(json_resp);;
            }

            //2. 根据不同的请求类型调用不同的处理函数
            if(req["optype"].asString() == "put_chess")
            {
                if(_status == GAME_OVER) 
                {
                    json_resp["optype"] = "put_chess";
                    json_resp["result"] = false;
                    json_resp["reason"] = "游戏已经结束";
                    return broadcast(json_resp);
                }
                json_resp = handle_chess(req, actor_uid);
                if(json_resp["winner"].asUInt64() != 0)
                {
                    uint64_t winner_id = json_resp["winner"].asUInt64();
                    //更新数据库用户id
                    uint64_t loser_id = winner_id == _white_id ? _black_id : _white_id;
                    _tb_user->win(winner_id);
                    _tb_user->lose(loser_id);
                    _status = GAME_OVER;
                }
            }
            else if(req["optype"].asString() == "chat")
            {
                json_resp = handle_chat(req, actor_uid);
            }
            else
            {
                json_resp["optype"] = req["optype"].asString();
                json_resp["result"] = false;
                json_resp["reason"] = "未知请求类型";
            }
            
            return broadcast(json_resp);;
        }

        /*将指定的信息广播给房间中所有玩家*/
        void broadcast(Json::Value &rsp)
        {
            //1. 对要响应的信息进行序列化，将Json::Value中的数据序列化成json格式字符串
            std::string body;
            json_util::serialize(rsp, body);

            //2. 获取房间中所有用户的通信连接
            //3. 发送响应信息
            wsserver_t::connection_ptr wconn = _online_user->get_conn_from_room(_white_id);
            if(wconn.get() != nullptr)
            {
                wconn->send(body);
            }
            wsserver_t::connection_ptr bconn = _online_user->get_conn_from_room(_black_id);
            if(bconn.get() != nullptr)
            {
                bconn->send(body);
            }
            return;
        }
};

//创建一个「指向 room 对象的共享智能指针」，让多个地方能共用同一个房间实例（因为是两人对战）
using room_ptr = std::shared_ptr<room>; 

// 管理所有五子棋房间 + 管理玩家在哪个房间
class room_manager{
    private:
        uint64_t _next_rid;
        std::mutex _mutex;
        user_table *_tb_user;
        online_manager *_online_user;
        std::unordered_map<uint64_t, room_ptr> _rooms;  //存房间id与房间对象 key-val
        std::unordered_map<uint64_t,  uint64_t> _users;  //用户id与房间id key-val
    public:
        /*初始化房间ID计数器*/
        room_manager(user_table *ut, online_manager *om)
        :_next_rid(1),
        _tb_user(ut),
        _online_user(om)
        {
            DLOG("房间管理模块初始化完毕!");
        }
        ~room_manager()
        {
            DLOG("房间管理模块即将销毁!");
        }
        
        //为两个用户创建用户，返回房间的智能指针管理对象
        room_ptr create_room(uint64_t uid1, uint64_t uid2)
        {
            //1. 两个用户匹配成功后创建房间，两个人均在游戏大厅还创建房间
            if(_online_user->is_in_hall(uid1) == false)
            {
                DLOG("用户： %lu 不在大厅中， 房间创建失败！", uid1);
                return room_ptr();
            }
            if(_online_user->is_in_hall(uid2) == false)
            {
                DLOG("用户： %lu 不在大厅中， 房间创建失败！", uid2);
                return room_ptr();
            }

            //2. 创建房间后，添加用户信息到房间
            std::unique_lock<std::mutex> lock(_mutex);

            room_ptr rp(new room(_next_rid, _tb_user, _online_user));
            rp->add_white_user(uid1);
            rp->add_black_user(uid2);

            //3. 管理房间信息
            _rooms.insert(std::make_pair(_next_rid, rp));
            _users.insert(std::make_pair(uid1, _next_rid));
            _users.insert(std::make_pair(uid2, _next_rid));

            //4. 创建完后，房间id++，给下个房间使用
            _next_rid++;

            //5. 返回房间信息

            return rp;
        }

        //通过房间id查找房间信息
        room_ptr get_room_by_rid(uint64_t rid)
        {
            std::unique_lock<std::mutex> lock(_mutex);
            auto it = _rooms.find(rid);
            if(it == _rooms.end())
            {   
                return room_ptr();
            }
            return it->second;
        }

        //通过用户id获取房间信息
        room_ptr get_room_by_uid(uint64_t uid)
        {
            std::unique_lock<std::mutex> lock(_mutex);
            auto it = _users.find(uid);
            if(it == _users.end())
            {   
                return room_ptr();
            }
            uint64_t rid = it->second;

            auto rit = _rooms.find(rid);
            if(rit == _rooms.end())
            {
                return room_ptr();
            }
            return rit->second;
        }
        
        //通过房间id销毁房间
        void remove_room(uint64_t rid)
        {
            //因为房间信息是通过shared_ptr在_rooms中进行管理
            //因此只要从shared_ptr从_rooms移除，shared_ptr计数器==0，外界没有对房间信息进行操作保存的情况下就会释放

            //1. 通过房间id获取房间信息
            room_ptr rp = get_room_by_rid(rid);
            if((rp.get()) == nullptr)
            {
                return;
            }

            //2. 通过房间信息获取房间内用户id
            uint64_t uid1 = rp->get_white_user();
            uint64_t uid2 = rp->get_black_user();

            //3. 移除房间管理中的用户id
            std::unique_lock<std::mutex> lock(_mutex);
            _users.erase(uid1);
            _users.erase(uid2);

            //4. 移除房间管理信息
            _rooms.erase(rid);

        }

        //删除房间中指定用户，如果房间中没有用户，销毁房间（用户连接断开时被调用）
        void remove_room_user(uint64_t uid)
        {
            room_ptr rp = get_room_by_uid(uid);
            if(rp.get() == nullptr)
            {
                return;
            }
            rp->handle_exit(uid);

            if(rp->player_count() == 0)
            {
                remove_room(rp->id());
            }
            return ;
        }
}; 


#endif
