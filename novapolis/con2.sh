#!/bin/sh
export "LDFLAGS=-L/usr/lib/ -lmysqlclient -L/usr/local/lib/ -lmysqlpp"
export "CFLAGS=-I/usr/include/mysql -I/usr/local/include/mysql++"
./configure --prefix-dir=/home/openttd/ --data-dir=cfg --shared-dir=cfg --enable-dedicated
