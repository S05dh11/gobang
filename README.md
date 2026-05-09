# Gobang - 在线五子棋对战平台

基于 C++ 的在线五子棋（五子连珠）多人对战游戏，支持实时匹配、WebSocket 通信、房间对战等功能。

## 项目架构

```
source/
├── gobang.cpp        # 主入口
├── server.hpp        # 服务器核心，HTTP/WS 路由与请求分发
├── session.hpp       # 会话管理（Cookie/Session 登录状态）
├── db.hpp            # MySQL 数据库操作（用户增删改查）
├── online.hpp        # 在线用户管理（大厅/房间）
├── matcher.hpp       # 匹配模块（按积分段位匹配对手）
├── room.hpp          # 游戏房间与房间管理（棋局逻辑）
├── util.hpp          # 工具类（JSON/MySQL/字符串/文件操作）
├── logger.hpp        # 日志模块
├── makefile          # 构建脚本
├── db.sql            # 数据库建表脚本
└── wwwroot/          # 前端静态资源
    ├── login.html
    ├── register.html
    ├── game_hall.html
    ├── game_room.html
    ├── css/
    ├── js/
    └── image/
```

## 技术栈

- **语言**: C++11
- **网络库**: websocketpp (WebSocket 长连接通信)
- **数据库**: MySQL
- **JSON**: jsoncpp
- **前端**: HTML/CSS/JavaScript + jQuery

## 功能模块

| 模块 | 说明 |
|------|------|
| 用户注册/登录 | HTTP 接口，密码校验，Session 管理 |
| 游戏大厅 | WebSocket 长连接，在线玩家管理 |
| 对战匹配 | 按积分段位分级匹配（青铜/白银/黄金） |
| 游戏房间 | 15x15 棋盘，下棋/聊天/胜负判定/掉线处理 |
| 房间管理 | 房间创建/销毁，玩家进出管理 |

## 快速开始

### 环境依赖

- g++ (支持 C++11)
- MySQL
- websocketpp
- jsoncpp
- boost

### 构建运行

```bash
# 1. 初始化数据库
mysql -u root -p < source/db.sql

# 2. 编译
cd source
make

# 3. 运行（默认监听 8888 端口）
./gobang
```

### 访问

浏览器打开 `http://localhost:8888`，注册账号后即可开始对战。

## 通信协议

### HTTP 接口

| 方法 | 路径 | 说明 |
|------|------|------|
| POST | /reg | 用户注册 |
| POST | /login | 用户登录 |
| GET | /info | 获取用户信息 |

### WebSocket 路径

| 路径 | 说明 |
|------|------|
| ws://host/hall | 游戏大厅长连接 |
| ws://host/room | 游戏房间长连接 |

## License

MIT
