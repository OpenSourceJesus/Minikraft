cmd_/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds := /bin/bash /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds.cmd

source_/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds := /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uklibparam/libparam.lds.S

deps_/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds := \
  /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uklibparam/include/uk/libparam.h \
    $(wildcard include/config/libuklibparam.h) \
  /home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/include/uk/config.h \

/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds: $(deps_/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds)

$(deps_/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/libuklibparam/libparam.lds):
