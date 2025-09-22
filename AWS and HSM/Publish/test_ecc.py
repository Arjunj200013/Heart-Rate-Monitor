from cryptoauthlib import *

ATCA_SUCCESS = 0x00
revision = bytearray(4)
randomnum = bytearray(32)

# Locate and load the compiled library
load_cryptoauthlib()
revision = bytearray(4)

cfg = cfg_ateccx08a_i2c_default()

cfg.iface_type = 0
cfg.devtype = 3
cfg.cfg.atcai2c.slave_address = 0x6A
cfg.cfg.atcai2c.bus = 1
cfg.cfg.atcai2c.baud = 1000000

init_status = atcab_init(cfg_ateccx08a_i2c_default())
print(f"Initialization Status: {init_status}")

pubkey = bytearray(64) 
atcab_get_pubkey(0, pubkey)
print(pubkey)
