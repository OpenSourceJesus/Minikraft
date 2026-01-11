deps_config := \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/app.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/vfscore/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukvmem/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uktimeconv/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uktest/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukstreambuf/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukstore/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uksparsebuf/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uksp/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uksglist/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukschedcoop/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uksched/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukrust/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukring/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukreloc/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukrandom/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukprint/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukpod/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukofw/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uknofault/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uknetdev/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukmpi/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukmmap/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uklock/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uklibparam/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uklibid/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukintctlr/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukgcov/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfs-virtiofs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfs-ramfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfs-devfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfile-pseudo/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfile/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfallocbuddy/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukfalloc/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukdebug/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukcpio/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukconsole/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukbus/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukboot/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukblkdev/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukbitops/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukbinfmt/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukatomic/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukargparse/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukallocstack/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukallocregion/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukallocpool/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukallocbbuddy/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ukalloc/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/uk9p/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ubsan/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/syscall_shim/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/ramfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-vfs-fstab/user/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/posix-vfs-fstab-user.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-vfs-fstab/builtin/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/posix-vfs-fstab-builtin.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-vfs-fstab/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-vfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-user/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-unixsocket/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-tty/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-timerfd/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-time/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-sysinfo/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-socket/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-process/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-poll/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-pipe/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-netlink/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-mmap/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-libdl/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-futex/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-fdtab/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-fdio/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-fd/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-eventfd/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/posix-environ/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/nolibc/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/isrlib/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/fdt/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/devfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib/9pfs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/libs.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/xenheaders/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/xengnttab/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/xenemgcons/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/xencons/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/xenbus/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/netfront/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/blkfront/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/xen/9pfront/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-xen.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/ring/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/pci/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/net/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/mmio/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/fs/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/bus/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/blk/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/9p/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-virtio.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukconsole/vgacons/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukconsole/pl011/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukconsole/ns16550/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-console.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukrandom/lcpu/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-random.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukps2/kbd/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-ukps2.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukintctlr/xpic/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukintctlr/gic/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-intctlr.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukbus/platform/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukbus/pci/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers-bus.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/virtio/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukrtc/pl031/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukrtc/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers/ukps2/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/drivers.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/plat/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/plat/xen/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/plat/kvm/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/plats.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/arch/arm/arm64/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/arch/arm/arm/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/arch/x86/x86_64/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/arch/Config.uk \
	/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/Config.uk

/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: \
	$(deps_config)

ifneq "$(UK_FULLVERSION)" "0.20.0~4cab67f"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(UK_CODENAME)" "Kiviuq"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(UK_ARCH)" "x86_64"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(HOST_ARCH)" "x86_64"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(UK_BASE)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(UK_APP)" "/home/gileadcosman/pythonlinux/unikraft-echo-server"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(UK_NAME)" "unikraft-echo-server"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_DIR)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_PLAT_BASE)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/plat"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_EPLAT_DIRS)" ""
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_EXCLUDEDIRS)" ""
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_DRIV_BASE)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/drivers"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_LIB_BASE)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/unikraft/lib"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_ELIB_DIRS)" "/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/libs/lwip"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif
ifneq "$(KCONFIG_EAPP_DIR)" "/home/gileadcosman/pythonlinux/unikraft-echo-server"
/home/gileadcosman/pythonlinux/unikraft-echo-server/.unikraft/build/kconfig/auto.conf: FORCE
endif

$(deps_config): ;
