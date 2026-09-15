//session模块：保存客户端的用户状态信息，并使用不可预测的会话标识

#ifndef __M_SESSION_H__
#define __M_SESSION_H__

#include "util.hpp"
#include <websocketpp/server.hpp>                 /*引入 WebSocket 服务器的核心功能*/
#include <websocketpp/config/asio_no_tls.hpp>     /*引入【非加密、异步】WebSocket 配置*/
#include <unordered_map>
#include <random>


typedef enum{
    UNLOGIN,
    LOGIN
} ss_status;

class session{
    private:
        uint64_t _ssid;             //标识符
        uint64_t _uid;              //用户id
        ss_status _status;          //用户状态：是否登录
        wsserver_t::timer_ptr _tp;  //session关联的定时器
        uint64_t _timer_gen;        //定时器代计数器，每次设置新定时器时递增
    public:
        session(uint64_t ssid):_ssid(ssid), _uid(0), _status(UNLOGIN), _timer_gen(0) { DLOG("SESSION %p 被创建！", this); }

        ~session(){ DLOG("SESSION %p 被释放！", this); }

        uint64_t ssid() { return _ssid; }

        void set_status(ss_status status) { _status = status; }

        void set_user(uint64_t uid) { _uid = uid; }

        uint64_t get_user() { return _uid; }

        bool is_login() { return (_status == LOGIN); }

        void set_timer(const wsserver_t::timer_ptr &tp) { _tp = tp; }

        //引用，返回的是本体，方便外部修改
        wsserver_t::timer_ptr &get_timer() { return _tp; }

        //获取现在是第几代定时器
        uint64_t timer_gen() { return _timer_gen; }
        //刷新一代，让旧定时器直接作废
        void inc_timer_gen() { _timer_gen++; }

};

#define SESSION_TIMEOUT 30000
#define SESSION_FOREVER -1

using session_ptr = std::shared_ptr<session>;

class session_manager{
    private:
        uint64_t _next_ssid;
        std::recursive_mutex _mutex;
        std::unordered_map<uint64_t, session_ptr> _session;
        wsserver_t *_server;
    public:
        session_manager(wsserver_t *srv):_next_ssid(1), _server(srv) { DLOG("session管理器初始化完毕!"); }
        ~session_manager() { DLOG("session管理器即将销毁!"); }

        session_ptr create_session(uint64_t uid, ss_status status)
        {
            std::unique_lock<std::recursive_mutex> lock(_mutex);
            //使用随机 Session ID，避免客户端通过递增值遍历其他用户会话
            std::random_device rd;
            uint64_t ssid = (static_cast<uint64_t>(rd()) << 32) ^ rd();
            if(ssid == 0) { ssid = _next_ssid; }
            while(_session.find(ssid) != _session.end()) { ++ssid; }
            session_ptr ssp(new session(ssid));
            ssp->set_user(uid);
            ssp->set_status(status);
            _session[ssp->ssid()] = ssp;

            _next_ssid = ssid + 1;
            return ssp;

        }

        void append_session(const session_ptr &ssp)
        {
            std::unique_lock<std::recursive_mutex> lock(_mutex);
            _session[ssp->ssid()] = ssp;
        }

        session_ptr get_session_by_ssid(uint64_t ssid)
        {
            std::unique_lock<std::recursive_mutex> lock(_mutex);
            auto it = _session.find(ssid);
            if(it == _session.end())
            {
                return session_ptr();
            }
            return it->second;
        }

        //带代校验的session删除：只有当 session 当前的 timer_gen 与 expected_gen 一致时才删除
        //这样被 cancel 的旧定时器回调触发时，代已不匹配，不会误删 session
        void remove_session_by_gen(uint64_t ssid, uint64_t expected_gen)
        {
            std::unique_lock<std::recursive_mutex> lock(_mutex);
            auto it = _session.find(ssid);
            if(it == _session.end())
            {
                return;
            }
            if(it->second->timer_gen() != expected_gen)
            {
                //代不匹配，说明定时器已被替换/取消，不删除
                return;
            }
            _session.erase(ssid);
        }

        void set_session_expire_time(uint64_t ssid, int ms)
        {
            //依赖于websocketpp的定时器来完成session生命周期的管理
            //在http通信的时候（登录、注册）session应具备生命周期，指定时间无通信后删除（短链http）
            //登录之后，创建session，session需要在指定时间无通信后删除
            //但是进入游戏大厅，或者游戏房间，这个session应该永久存在
            //等退出游戏大厅，或者游戏房间，这是session应该被重新设置为临时，在长时间无通信后被删除
            //在客户端建立websocket长连接之后，session应该是永久存在的

            session_ptr ssp = get_session_by_ssid(ssid);

            if(ssp.get() == nullptr)                               //获取智能指针内部保存的原始指针session*
            {
                return;
            }
            wsserver_t::timer_ptr tp = ssp->get_timer();           //如果session对象存在，获取超时定时器设置的是多少

            //1. 因为没有超时定时设置，所以session永久存在，且我们也想设置永久存在
            if(tp.get() == nullptr && ms == SESSION_FOREVER)
            {
                return;
            }

            //2. 因为没有超时定时设置，所以session永久存在，但我们想设置定时删除
            else if(tp.get() == nullptr && ms != SESSION_FOREVER)
            {
                ssp->inc_timer_gen();
                //自带定时器创建函数，需要传入超时时间和需要调用回调函数;
                //等待 ms 毫秒后，调用当前 session_manager 的 remove_session_by_gen 函数（带代校验）
                //成员函数不会不能自己跑，必须知道谁调用的它，我们这里让他自己调用自己，所以传入this指针
                wsserver_t::timer_ptr tmp_tp = _server->set_timer(ms,
                    std::bind(&session_manager::remove_session_by_gen, this, ssid, ssp->timer_gen()));
                //这个是我自己创建的，直接把系统函数创建的定时器对象传入session里面，方便修改
                ssp->set_timer(tmp_tp);
            }

            //3. 在session设置了定时删除的情况下，我们想将session设置为永久存在
             else if(tp.get() != nullptr && ms == SESSION_FOREVER)
            {
                //先递增代，这样旧定时器回调触发时代会不匹配，不会误删session
                ssp->inc_timer_gen();
                tp->cancel();
                ssp->set_timer(wsserver_t::timer_ptr());//将session关联的定时器设置为空
            }

            //4. 在session设置了定时删除的情况下，我们想将session重置删除时间
            else if(tp.get() != nullptr && ms != SESSION_FOREVER)
            {
                //先递增代，使旧定时器回调失效
                ssp->inc_timer_gen();
                tp->cancel();
                ssp->set_timer(wsserver_t::timer_ptr());//将session关联的定时器设置为空
                //创建新定时器，绑定带代校验的删除函数
                wsserver_t::timer_ptr tmp_tp = _server->set_timer(ms,
                    std::bind(&session_manager::remove_session_by_gen, this, ssid, ssp->timer_gen()));
                //重新设置session关联的定时器
                ssp->set_timer(tmp_tp);
            }


        }

};

#endif
