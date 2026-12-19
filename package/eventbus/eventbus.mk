################################################################################
#
# eventbus - event: a small message bus (source in src/)
#
################################################################################

EVENTBUS_VERSION = 1
EVENTBUS_SITE = $(BR2_EXTERNAL_LICHEEPI_NANO_PATH)/package/eventbus/src
EVENTBUS_SITE_METHOD = local
EVENTBUS_LICENSE = GPL-3.0+

define EVENTBUS_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -Wall -o $(@D)/event $(@D)/event.c $(TARGET_LDFLAGS)
endef

define EVENTBUS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/event $(TARGET_DIR)/usr/bin/event
endef

$(eval $(generic-package))
