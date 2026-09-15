-- 数据库初始化：密码保存 SHA-256 摘要，数值字段不允许为空
drop database if  exists gobang;
create database if not exists gobang;
use gobang;
create table if not exists user(
    id int primary key auto_increment,
    username varchar(32) unique key not null,
    password varchar(128) not null,
    score int not null default 1000,
    total_count int not null default 0,
    win_count int not null default 0
);
