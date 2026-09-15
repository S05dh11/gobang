//服务器模块：补充请求校验、身份校验和静态资源安全处理
#ifndef __M_SRV_H__
#define __M_SRV_H__
#include "db.hpp"
#include "matcher.hpp"
#include "online.hpp"
#include "room.hpp"
#include "session.hpp"
#include "util.hpp"
#include <cctype>

#define WWWROOT "./wwwroot/"
class gobang_server{
    private:
        std::string _web_root;//静态资源根目录 ./wwwroot/      /register.html ->  ./wwwroot/register.html
        wsserver_t _wssrv;
        user_table _ut;
        online_manager _om;
        room_manager _rm;
        matcher _mm;
        session_manager _sm;
    private:
        //静态资源请求的处理
        void file_handler(wsserver_t::connection_ptr &conn) 
        {
            //1. 获取到请求uri-资源路径，了解客户端请求的页面文件名称
            websocketpp::http::parser::request req = conn->get_request();
            std::string uri = req.get_uri();
            //2. 组合出文件的实际路径   相对根目录 + uri
            //拒绝路径穿越和反斜杠，静态资源只能位于 wwwroot 目录内
            if(uri.find("..") != std::string::npos || uri.find('\\') != std::string::npos ||
               uri.find("%2e") != std::string::npos || uri.find("%2E") != std::string::npos ||
               uri.find("%2f") != std::string::npos || uri.find("%2F") != std::string::npos)
            {
                conn->set_status(websocketpp::http::status_code::forbidden);
                conn->set_body("Forbidden");
                return;
            }
            std::string realpath = _web_root + uri;
            //3. 如果请求的是个目录，增加一个后缀  login.html,    /  ->  /login.html   默认到登录界面
            if (!realpath.empty() && realpath.back() == '/') {
                realpath += "login.html";
            }
            //4. 读取文件内容
            Json::Value resp_json;
            std::string body;
            bool ret = file_util::read(realpath, body);
            //  1. 文件不存在，读取文件内容失败，返回404
            if (ret == false) {
                body += "<html>";
                body += "<head>";
                body += "<meta charset='UTF-8'/>";
                body += "</head>";
                body += "<body>";
                body += "<h1> Not Found </h1>";
                body += "</body>";
                conn->set_status(websocketpp::http::status_code::not_found);
                conn->set_body(body);
                return;
            }
            //5. 设置响应正文
            conn->set_body(body);
            conn->set_status(websocketpp::http::status_code::ok);
        }
        
        //统一封装 HTTP 响应：构造 JSON 格式的响应体并设置状态码、响应头
        void http_resp(wsserver_t::connection_ptr &conn, 
                    bool result, 
                    websocketpp::http::status_code::value code, 
                    const std::string &reason) 
        {
            Json::Value resp_json;
            resp_json["result"] = result;
            resp_json["reason"] = reason;
            std::string resp_body;
            json_util::serialize(resp_json, resp_body);
            conn->set_status(code);
            conn->set_body(resp_body);
            conn->append_header("Content-Type", "application/json");  //告诉浏览器返回JSON格式，按JSON解析
            return;
        }

        //用户注册功能请求的处理 获取请求内容-用户信息插入到数据库
        void reg(wsserver_t::connection_ptr &conn) 
        {
            //1. 获取到请求正文
            std::string req_body = conn->get_request_body();
            //2. 对正文进行json反序列化，得到用户名和密码
            Json::Value login_info;
            bool ret = json_util::unserialize(req_body, login_info);
            if (ret == false) {
                DLOG("反序列化注册信息失败");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请求的正文格式错误");
            }
            //3. 进行数据库的用户新增操作
            if (login_info["username"].isNull() || login_info["password"].isNull()) {
                DLOG("用户名密码不完整");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请输入用户名/密码");
            }
            ret = _ut.insert(login_info);
            if (ret == false) {
                DLOG("向数据库插入数据失败");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "用户名已经被占用!");
            }
            //  如果成功了，则返回200
            return http_resp(conn, true, websocketpp::http::status_code::ok, "注册用户成功");
        }

        //用户登录功能请求的处理 验证是否登录成功-创建session
        void login(wsserver_t::connection_ptr &conn) 
        {
            //1. 获取请求正文，并进行json反序列化，得到用户名和密码
            std::string req_body = conn->get_request_body();
            Json::Value login_info;
            bool ret = json_util::unserialize(req_body, login_info);
            if (ret == false) {
                DLOG("反序列化登录信息失败");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请求的正文格式错误");
            }
            //2. 校验正文完整性，进行数据库的用户信息验证
            if (login_info["username"].isNull() || login_info["password"].isNull()) {
                DLOG("用户名密码不完整");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "请输入用户名/密码");
            }
            ret = _ut.login(login_info);
            if (ret == false) {
                //  1. 如果验证失败，则返回400
                DLOG("用户名密码错误");
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "用户名密码错误");
            }
            //3. 如果验证成功，给客户端创建session
            uint64_t uid = login_info["id"].asUInt64();
            session_ptr ssp = _sm.create_session(uid, LOGIN);  //创建成功返回智能指针ssid，一个新的session对象
            if (ssp.get() == nullptr) {
                DLOG("创建会话失败");
                return http_resp(conn, false, websocketpp::http::status_code::internal_server_error , "创建会话失败");
            }
            _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
            //4. 设置响应头部：Set-Cookie,将sessionid通过cookie返回
            //限制 Cookie 作用域并禁止脚本读取，降低会话被窃取的风险
            std::string cookie_ssid = "SSID=" + std::to_string(ssp->ssid()) + "; Path=/; HttpOnly; SameSite=Lax";
            conn->append_header("Set-Cookie", cookie_ssid);
            return http_resp(conn, true, websocketpp::http::status_code::ok , "登录成功");
        }

        // 从Cookie字符串中，根据指定key获取对应的val ; 示例：Cookie: SSID=xxx; path=/  → 传入key=SSID，就能拿到val=xxx
        bool get_cookie_val(const std::string &cookie_str, const std::string &key,  std::string &val) 
        {
            //1. 以 ; 作为间隔，对字符串进行分割，得到各个单个的cookie信息
            std::string sep = ";";
            std::vector<std::string> cookie_arr;
            string_util::split(cookie_str, sep, cookie_arr);
            for (auto str : cookie_arr) {
                while(!str.empty() && std::isspace(static_cast<unsigned char>(str.front()))) { str.erase(str.begin()); }
                while(!str.empty() && std::isspace(static_cast<unsigned char>(str.back()))) { str.pop_back(); }
                //2. 对单个cookie字符串，以 = 为间隔进行分割，得到key和val
                std::vector<std::string> tmp_arr;
                size_t equal_pos = str.find('=');
                if (equal_pos == std::string::npos) { continue; }
                tmp_arr.push_back(str.substr(0, equal_pos));
                tmp_arr.push_back(str.substr(equal_pos + 1));
                if (tmp_arr[0] == key) {
                    val = tmp_arr[1];
                    return true;
                }
            }
            return false;
        }

        //用户信息获取功能请求的处理 客户端带着 Cookie (SSID) 过来 → 服务器验证登录状态 → 查到了就返回用户信息
        void info(wsserver_t::connection_ptr &conn) 
        {
            Json::Value err_resp;
            // 1. 获取请求信息中的Cookie，从Cookie中获取ssid
            std::string cookie_str = conn->get_request_header("Cookie");
            if (cookie_str.empty()) {
                //如果没有cookie，返回错误：没有cookie信息，让客户端重新登录
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "找不到cookie信息，请重新登录");
            }
            // 1.5. 从cookie中取出ssid
            std::string ssid_str;
            bool ret = get_cookie_val(cookie_str, "SSID", ssid_str);
            if (ret == false) {
                //cookie中没有ssid，返回错误：没有ssid信息，让客户端重新登录
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "找不到ssid信息，请重新登录");
            }
            // 2. 在session管理中查找对应的会话信息
            //Cookie 来自客户端，转换失败时返回未登录，不能让异常冒泡到事件循环
            uint64_t ssid = 0;
            size_t parsed = 0;
            try { ssid = std::stoull(ssid_str, &parsed); }
            catch(...) { return http_resp(conn, false, websocketpp::http::status_code::bad_request, "ssid信息无效"); }
            if(parsed != ssid_str.size()) { return http_resp(conn, false, websocketpp::http::status_code::bad_request, "ssid信息无效"); }
            session_ptr ssp = _sm.get_session_by_ssid(ssid);
            if (ssp.get() == nullptr) {
                //没有找到session，则认为登录已经过期，需要重新登录
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "登录过期，请重新登录");
            }
            // 3. 从数据库中取出用户信息，进行序列化发送给客户端
            uint64_t uid = ssp->get_user();
            Json::Value user_info;
            ret = _ut.select_by_id(uid, user_info);
            if (ret == false) {
                //获取用户信息失败，返回错误：找不到用户信息
                return http_resp(conn, false, websocketpp::http::status_code::bad_request, "找不到用户信息，请重新登录");
            }
            std::string body;
            json_util::serialize(user_info, body);
            conn->set_body(body);
            conn->append_header("Content-Type", "application/json");
            conn->set_status(websocketpp::http::status_code::ok);
            // 4. 刷新session的过期时间
            _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
        }

        // HTTP请求回调处理函数 —— 服务器的总路由/请求分发中心
        // 收到客户端HTTP请求时，会进入这个函数，根据请求方法+路径找到对应的处理逻辑
        void http_callback(websocketpp::connection_hdl hdl) 
        {
            wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
            websocketpp::http::parser::request req = conn->get_request();
            std::string method = req.get_method();
            std::string uri = req.get_uri();
            if (method == "POST" && uri == "/reg") {
                return reg(conn);
            }else if (method == "POST" && uri == "/login") {
                return login(conn);
            }else if (method == "GET" && uri == "/info") {
                return info(conn);
            }else {
                return file_handler(conn);
            }
        }

        // 封装WebSocket响应：将JSON对象序列化后，发送给客户端
        void ws_resp(wsserver_t::connection_ptr conn, Json::Value &resp) 
        {
            std::string body;
            json_util::serialize(resp, body);
            conn->send(body);
        }

        //通过ssid获取session 找cookie-找ssid-找session-将结果发送给客户端 - 验证登录状态
        session_ptr get_session_by_cookie(wsserver_t::connection_ptr conn) 
        {
            Json::Value err_resp;
            // 1. 获取请求信息中的Cookie，从Cookie中获取ssid
            std::string cookie_str = conn->get_request_header("Cookie");
            if (cookie_str.empty()) {
                //如果没有cookie，返回错误：没有cookie信息，让客户端重新登录
                err_resp["optype"] = "hall_ready";
                err_resp["reason"] = "没有找到cookie信息，需要重新登录";
                err_resp["result"] = false;
                ws_resp(conn, err_resp);
                return session_ptr();  //没找到返回一个空指针
            }
            // 1.5. 从cookie中取出ssid
            std::string ssid_str;
            bool ret = get_cookie_val(cookie_str, "SSID", ssid_str);
            if (ret == false) {
                //cookie中没有ssid，返回错误：没有ssid信息，让客户端重新登录
                err_resp["optype"] = "hall_ready";
                err_resp["reason"] = "没有找到SSID信息，需要重新登录";
                err_resp["result"] = false;
                ws_resp(conn, err_resp);
                return session_ptr();
            }
            // 2. 在session管理中查找对应的会话信息
            //Cookie 来自客户端，转换失败时返回认证失败，不能让异常冒泡到事件循环
            uint64_t ssid = 0;
            size_t parsed = 0;
            try { ssid = std::stoull(ssid_str, &parsed); }
            catch(...) {
                err_resp["optype"] = "hall_ready";
                err_resp["reason"] = "SSID信息无效，需要重新登录";
                err_resp["result"] = false;
                ws_resp(conn, err_resp);
                return session_ptr();
            }
            if(parsed != ssid_str.size()) {
                err_resp["optype"] = "hall_ready";
                err_resp["reason"] = "SSID信息无效，需要重新登录";
                err_resp["result"] = false;
                ws_resp(conn, err_resp);
                return session_ptr();
            }
            session_ptr ssp = _sm.get_session_by_ssid(ssid);
            if (ssp.get() == nullptr) {
                //没有找到session，则认为登录已经过期，需要重新登录
                err_resp["optype"] = "hall_ready";
                err_resp["reason"] = "没有找到session信息，需要重新登录";
                err_resp["result"] = false;
                ws_resp(conn, err_resp);
                return session_ptr();
            }
            return ssp;
        }

        //顶号接管：当同一用户的新连接建立而旧连接尚未断开时（典型场景：对局结束
        //后从房间返回大厅，旧房间连接的关闭事件晚于新大厅连接的建立），
        //主动断开旧连接并清理其在线/匹配/房间状态，由新连接接管，避免误判"重复登录"
        void takeover_old_connection(uint64_t uid)
        {
            //1. 清理旧的大厅连接与匹配队列
            wsserver_t::connection_ptr old_hall = _om.get_conn_from_hall(uid);
            if (old_hall.get() != nullptr) {
                _om.exit_game_hall(uid, old_hall);
                _mm.del(uid);
                websocketpp::lib::error_code ec;
                _wssrv.close(old_hall->get_handle(), websocketpp::close::status::normal, "账号在其它客户端登录", ec);
            }
            //2. 清理旧的房间连接与房间占用（对局中则按掉线判负结算）
            wsserver_t::connection_ptr old_room = _om.get_conn_from_room(uid);
            if (old_room.get() != nullptr) {
                _om.exit_game_room(uid, old_room);
                _rm.remove_room_user(uid);
                websocketpp::lib::error_code ec;
                _wssrv.close(old_room->get_handle(), websocketpp::close::status::normal, "账号在其它客户端登录", ec);
            }
        }

        //游戏大厅长连接建立成功
        void wsopen_game_hall(wsserver_t::connection_ptr conn) 
        {
            
            Json::Value resp_json;
            //1. 登录验证--判断当前客户端是否已经成功登录
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                return;
            }
            //2. 若玩家已在大厅/房间，多为旧连接尚未断开完成的时序竞争（如对局结束
            //返回大厅），直接接管清理旧连接，不再误报"重复登录"
            if (_om.is_in_hall(ssp->get_user()) || _om.is_in_room(ssp->get_user())) {
                takeover_old_connection(ssp->get_user());
            }
            //3. 将当前客户端以及连接加入到游戏大厅
            if(!_om.enter_game_hall(ssp->get_user(), conn))
            {
                resp_json["optype"] = "hall_ready";
                resp_json["reason"] = "玩家已经在大厅中";
                resp_json["result"] = false;
                return ws_resp(conn, resp_json);
            }
            //4. 给客户端响应游戏大厅连接建立成功
            resp_json["optype"] = "hall_ready";
            resp_json["result"] = true;
            ws_resp(conn, resp_json);
            //5. 记得将session设置为永久存在
            _sm.set_session_expire_time(ssp->ssid(), SESSION_FOREVER);
        }

        //游戏房间长连接建立成功
        void wsopen_game_room(wsserver_t::connection_ptr conn) 
        {
            Json::Value resp_json;
            //1. 获取当前客户端的session
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                return;
            }
            //2. 若玩家已在大厅/房间，多为旧连接尚未断开完成的时序竞争，
            //直接接管清理旧连接，不再误报"重复登录"
            if (_om.is_in_hall(ssp->get_user()) || _om.is_in_room(ssp->get_user())) {
                takeover_old_connection(ssp->get_user());
            }
            //3. 判断当前用户是否已经创建好了房间 --- 房间管理（两人单独对战的房间）
            room_ptr rp = _rm.get_room_by_uid(ssp->get_user());
            if (rp.get() == nullptr) {
                resp_json["optype"] = "room_ready";
                resp_json["reason"] = "没有找到玩家的房间信息";
                resp_json["result"] = false;
                return ws_resp(conn, resp_json);
            }
            //4. 将当前用户添加到在线用户管理的游戏房间中
            if(!_om.enter_game_room(ssp->get_user(), conn))
            {
                resp_json["optype"] = "room_ready";
                resp_json["reason"] = "玩家已经在房间中";
                resp_json["result"] = false;
                return ws_resp(conn, resp_json);
            }
            //5. 将session重新设置为永久存在
            _sm.set_session_expire_time(ssp->ssid(), SESSION_FOREVER);
            //6. 回复房间准备完毕
            resp_json["optype"] = "room_ready";
            resp_json["result"] = true;
            resp_json["room_id"] = (Json::UInt64)rp->id();
            resp_json["uid"] = (Json::UInt64)ssp->get_user();
            resp_json["white_id"] = (Json::UInt64)rp->get_white_user();
            resp_json["black_id"] = (Json::UInt64)rp->get_black_user();
            return ws_resp(conn, resp_json);
        }


        //websocket长连接建立成功之后的处理函数
        void wsopen_callback(websocketpp::connection_hdl hdl) 
        {
            wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
            websocketpp::http::parser::request req = conn->get_request();
            std::string uri = req.get_uri();
            if (uri == "/hall") {
                //建立了游戏大厅的长连接
                return wsopen_game_hall(conn);
            }else if (uri == "/room") {
                //建立了游戏房间的长连接
                return wsopen_game_room(conn);
            }
        }

        //游戏大厅长连接断开的处理
        void wsclose_game_hall(wsserver_t::connection_ptr conn) 
        {  
            //1. 登录验证--判断当前客户端是否已经成功登录
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                return;
            }
            //1. 将玩家从游戏大厅中移除（仅当记录的连接就是本次断开的连接时才移除）
            //若返回 false 说明旧连接已被新连接接管，直接返回，避免误删新连接的会话状态
            if (_om.exit_game_hall(ssp->get_user(), conn) == false) {
                return;
            }
            _mm.del(ssp->get_user());
            //2. 将session恢复生命周期的管理，设置定时销毁
            _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
        }

        //游戏房间长连接断开的处理
        void wsclose_game_room(wsserver_t::connection_ptr conn) 
        {
            //获取会话信息，识别客户端
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                return;
            }
            //1. 将玩家从在线用户管理中移除（仅当记录的连接就是本次断开的连接时才移除）
            //若返回 false 说明旧连接已被新连接接管，直接返回，避免误删新连接的会话状态
            if (_om.exit_game_room(ssp->get_user(), conn) == false) {
                return;
            }
            //2. 将session回复生命周期的管理，设置定时销毁
            _sm.set_session_expire_time(ssp->ssid(), SESSION_TIMEOUT);
            //3. 将玩家从游戏房间中移除，房间中所有用户退出了就会销毁房间
            _rm.remove_room_user(ssp->get_user());
        }

        //websocket连接断开前的处理
        void wsclose_callback(websocketpp::connection_hdl hdl) 
        {
            wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
            websocketpp::http::parser::request req = conn->get_request();
            std::string uri = req.get_uri();
            if (uri == "/hall") {
                //建立了游戏大厅的长连接
                return wsclose_game_hall(conn);
            }else if (uri == "/room") {
                //建立了游戏房间的长连接
                return wsclose_game_room(conn);
            }
        }

        void wsmsg_game_hall(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg) {
            Json::Value resp_json;
            std::string resp_body;
            //1. 身份验证，当前客户端到底是哪个玩家
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                return;
            }
            //2. 获取请求信息
            std::string req_body = msg->get_payload();   //拿到客户端发送的字符串
            Json::Value req_json;
            bool ret = json_util::unserialize(req_body, req_json);
            if (ret == false) {
                resp_json["result"] = false;
                resp_json["reason"] = "请求信息解析失败";
                return ws_resp(conn, resp_json);
            }
            //3. 对于请求进行处理：
            if (!req_json["optype"].isNull() && req_json["optype"].asString() == "match_start"){
                //  开始对战匹配：通过匹配模块，将用户添加到匹配队列中
                _mm.add(ssp->get_user());
                resp_json["optype"] = "match_start";
                resp_json["result"] = true;
                return ws_resp(conn, resp_json);
            }else if (!req_json["optype"].isNull() && req_json["optype"].asString() == "match_stop") {
                //  停止对战匹配：通过匹配模块，将用户从匹配队列中移除
                _mm.del(ssp->get_user());
                resp_json["optype"] = "match_stop";
                resp_json["result"] = true;
                return ws_resp(conn, resp_json);
            }
            resp_json["optype"] = "unknow";
            resp_json["reason"] = "请求类型未知";
            resp_json["result"] = false;
            return ws_resp(conn, resp_json);
        }

        void wsmsg_game_room(wsserver_t::connection_ptr conn, wsserver_t::message_ptr msg) 
        {
            Json::Value resp_json;
            //1. 获取客户端session，识别客户端身份
            session_ptr ssp = get_session_by_cookie(conn);
            if (ssp.get() == nullptr) {
                DLOG("房间-没有找到会话信息");
                return;
            }
            //2. 获取客户端房间信息
            room_ptr rp = _rm.get_room_by_uid(ssp->get_user());
            if (rp.get() == nullptr) {
                resp_json["optype"] = "unknow";
                resp_json["reason"] = "没有找到玩家的房间信息";
                resp_json["result"] = false;
                DLOG("房间-没有找到玩家房间信息");
                return ws_resp(conn, resp_json);
            }
            //3. 对消息进行反序列化
            Json::Value req_json;
            std::string req_body = msg->get_payload();
            bool ret = json_util::unserialize(req_body, req_json);
            if (ret == false) {
                resp_json["optype"] = "unknow";
                resp_json["reason"] = "请求解析失败";
                resp_json["result"] = false;
                DLOG("房间-反序列化请求失败");
                return ws_resp(conn, resp_json);
            }
            DLOG("房间：收到房间请求，开始处理....");
            //4. 通过房间模块进行消息请求的处理
            return rp->handle_request(req_json, ssp->get_user());
        }

        void wsmsg_callback(websocketpp::connection_hdl hdl, wsserver_t::message_ptr msg) {
            //websocket长连接通信处理
            wsserver_t::connection_ptr conn = _wssrv.get_con_from_hdl(hdl);
            websocketpp::http::parser::request req = conn->get_request();
            std::string uri = req.get_uri();
            if (uri == "/hall") {
                //建立了游戏大厅的长连接
                return wsmsg_game_hall(conn, msg);
            }else if (uri == "/room") {
                //建立了游戏房间的长连接
                return wsmsg_game_room(conn, msg);
            }
        }
    public:
        /*进行成员初始化，以及服务器回调函数的设置*/
        gobang_server(const std::string &host,
               const std::string &user,
               const std::string &pass,
               const std::string &dbname,
               uint16_t port = 3306,
               const std::string &wwwroot = WWWROOT):
               _web_root(wwwroot), _ut(host, user, pass, dbname, port),
               _rm(&_ut, &_om), _sm(&_wssrv), _mm(&_rm, &_ut, &_om) {
            _wssrv.set_access_channels(websocketpp::log::alevel::none);
            _wssrv.init_asio();
            _wssrv.set_reuse_addr(true);
            _wssrv.set_http_handler(std::bind(&gobang_server::http_callback, this, std::placeholders::_1));
            _wssrv.set_open_handler(std::bind(&gobang_server::wsopen_callback, this, std::placeholders::_1));
            _wssrv.set_close_handler(std::bind(&gobang_server::wsclose_callback, this, std::placeholders::_1));
            _wssrv.set_message_handler(std::bind(&gobang_server::wsmsg_callback, this, std::placeholders::_1, std::placeholders::_2));
        }
        /*启动服务器*/
        void start(int port) {
            _wssrv.listen(port);
            _wssrv.start_accept();
            _wssrv.run();
        }
};
#endif
