//匹配模块：保证队列去重、正确等待并支持线程安全退出
#ifndef __M_MATCHER_H__
#define __M_MATCHER_H__

#include <list>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <thread>
#include <algorithm>
#include "util.hpp"
#include "db.hpp"
#include "room.hpp"
#include "online.hpp"

template <class T>
class match_queue{
    private:
        std::list<T> _list;               //用链表而不直接用队列是我们中间需要删除数据
        std::mutex _mutex;                //实现线程安全
        std::condition_variable _cond;    //为了阻塞消费者的条件变量，队列中的元素 < 2 则阻塞

    public:
        //获取元素个数
        int size()
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _list.size();
        }

        //判断是否为空
        bool empty()
        {
            std::unique_lock<std::mutex> lock(_mutex);
            return _list.empty();
        }

        //阻塞线程
        //等待队列中至少有指定数量的元素，避免检查和等待之间丢失唤醒
        bool wait_for_size(size_t count, const std::atomic<bool> &stop)
        {
            std::unique_lock<std::mutex> lock(_mutex);
            _cond.wait(lock, [&]() {
                return stop.load() || _list.size() >= count;
            });
            return !stop.load();
        }

        //唤醒等待线程，供匹配器安全退出时使用
        void notify_all() { _cond.notify_all(); }

        //入队数据，唤醒阻塞线程
        void push(const T &data)
        {
            
            std::unique_lock<std::mutex> lock(_mutex);
            //同一用户只能进入一次匹配队列，避免重复点击造成自己匹配自己
            if(std::find(_list.begin(), _list.end(), data) == _list.end())
            {
                _list.push_back(data);
            }
            //唤醒所有正在等待的线程
            _cond.notify_all();
        }

        //出队数据
        bool pop(T &data)
        {
            
            std::unique_lock<std::mutex> lock(_mutex);
            if(_list.empty() == true)
            {
                return false;
            }
            data = _list.front();
            _list.pop_front();

            return true;
        }

        //移除指定数据
        void remove(const T &data)
        {
            
            std::unique_lock<std::mutex> lock(_mutex);
            _list.remove(data);
        }

};

class matcher
{
    private:
    //匹配队列
        match_queue<uint64_t> _q_normal;
        match_queue<uint64_t> _q_high;
        match_queue<uint64_t> _q_super;
    //对应匹配队列的处理线程    
        std::thread _th_normal;
        std::thread _th_high;
        std::thread _th_super;
        
    //获取需要的操作句柄
        room_manager *_rm;
        user_table *_ut;
        online_manager *_om;
        std::atomic<bool> _stop;
    private:
        void handle_match(match_queue<uint64_t> &mq) //引用
        {
            while(!_stop.load())
            {
                //1. 队列人数不足时阻塞，析构时由 stop 标志唤醒
                if(!mq.wait_for_size(2, _stop))
                {
                    break;
                }
                //2. 走下来代表人数够了， 出队两个玩家
                uint64_t uid1;
                uint64_t uid2;

                bool ret = mq.pop(uid1);
                if(ret == false){ continue; }
                
                ret = mq.pop(uid2);
                if(ret == false)
                {   
                    this->add(uid1);
                    continue; 
                }

                //3. 校验两个玩家是否在线，如果有人掉线，则要把另一个人重新添加入队列
                wsserver_t::connection_ptr conn1 = _om->get_conn_from_hall(uid1);
                if(conn1.get() == nullptr)
                {
                    this->add(uid2);
                    continue;
                }

                wsserver_t::connection_ptr conn2 = _om->get_conn_from_hall(uid2);
                if(conn2.get() == nullptr)
                {
                    this->add(uid1);
                    continue;
                }

                //4. 为两个玩家创建房间，并把玩家加入房间
                room_ptr rp = _rm->create_room(uid1, uid2);
                if(rp.get() == nullptr)
                {
                    this->add(uid1);
                    this->add(uid2);
                    continue;
                }

                //匹配成功后立即退出大厅在线表，避免房间连接建立时被误判为重复登录
                _om->exit_game_hall(uid1);
                _om->exit_game_hall(uid2);

                //5. 对两个玩家进行响应
                Json::Value resp;
                resp["optype"] = "match_success";
                resp["result"] = true;

                std::string body;
                json_util::serialize(resp, body);
                conn1->send(body);
                conn2->send(body);
                
            }
        }
    //线程入口函数
        void th_normal_entry() 
        {
            return handle_match(_q_normal);
        }
        void th_high_entry()  //线程入口函数
        {
            return handle_match(_q_high);
        }
        void th_super_entry()  //线程入口函数
        {
            return handle_match(_q_super);
        }
    public:
        matcher(room_manager *rm, user_table *ut, online_manager *om)
        :_rm(rm),
            _ut(ut),
        _om(om),
        _stop(false),
    //std::thread( 要跑的函数 , 属于哪个对象 )
        _th_normal(std::thread(&matcher::th_normal_entry, this)),
        _th_high(std::thread(&matcher::th_high_entry, this)),
        _th_super(std::thread(&matcher::th_super_entry, this))
        {
            DLOG("游戏匹配模块初始化完毕！");
        }

        //停止匹配线程，避免服务器退出时 std::thread 仍处于 joinable 状态
        ~matcher()
        {
            _stop.store(true);
            _q_normal.notify_all();
            _q_high.notify_all();
            _q_super.notify_all();
            if(_th_normal.joinable()) { _th_normal.join(); }
            if(_th_high.joinable()) { _th_high.join(); }
            if(_th_super.joinable()) { _th_super.join(); }
        }

        bool add(uint64_t uid)
        {
            //根据玩家的分数来判定玩家段位，添加到对应的匹配队列
            //1. 根据用户id，获取玩家信息
            Json::Value user;
            bool ret = _ut->select_by_id(uid, user);
            if(ret == false)
            {
                DLOG("获取玩家:%ld 信息失败！", uid);
                return false;
            }
            //2. 添加到指定的队列中
            int score = user["score"].asInt();
            if(score < 2000)
            {
                _q_normal.push(uid);
            }
            else if(score >= 2000 && score < 3000)
            {
                _q_high.push(uid);
            }
            else
            {
                _q_super.push(uid);
            }

            return true;
        }

        bool del(uint64_t uid)
        {
            //1. 根据用户id，获取玩家信息
            Json::Value user;
            bool ret = _ut->select_by_id(uid, user);
            if(ret == false)
            {
                DLOG("获取玩家:%ld 信息失败！", uid);
                return false;
            }
            //2. 从所属队列中删除
            int score = user["score"].asInt();
            if(score < 2000)
            {
                _q_normal.remove(uid);
            }
            else if(score >= 2000 && score < 3000)
            {
                _q_high.remove(uid);
            }
            else
            {
                _q_super.remove(uid);
            }

            return true;
        }

};

#endif
