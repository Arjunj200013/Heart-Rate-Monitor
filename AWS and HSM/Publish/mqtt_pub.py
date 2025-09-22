import boto3
import time
import base64
import json
import binascii
import subprocess
from AWSIoTPythonSDK.MQTTLib import AWSIoTMQTTClient
from cryptoauthlib import *

# Configuration Constants
CLIENT_ID = "your-client-id"
ENDPOINT = "your-endpoint.amazonaws.com"
ROOT_CA_PATH = "root-CA.crt"
PRIVATE_KEY_PATH = "private.key"
CERTIFICATE_PATH = "certificate.pem.crt"
TOPIC = "topic"

def ecc608_init():
    """
    Initialize the ATECC608A secure element and print the public key.
    """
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
    print(binascii.hexlify(pubkey).decode())
   
def connect_mqtt(): 
    """
    Connect to AWS IoT Core using MQTT over TLS.
    Returns the connected MQTT client.
    """   
    client = AWSIoTMQTTClient(CLIENT_ID)
    client.configureEndpoint(ENDPOINT, 443)
    client.configureCredentials(ROOT_CA_PATH, PRIVATE_KEY_PATH, CERTIFICATE_PATH)
    client.configureOfflinePublishQueueing(-1)  # Infinite offline Publish queueing
    client.configureDrainingFrequency(2)  # Draining: 2 Hz
    client.configureConnectDisconnectTimeout(10)  # 10 sec
    client.configureMQTTOperationTimeout(15)  # 5 sec
    client.configureAutoReconnectBackoffTime(1, 32, 20)
    rc=client.connect()
    if rc==True:
        print("Connected")
    else:
        print("Connection failed")
    return client
    
def publish(client):
    """
    Read data from file, sign it, and publish to MQTT topic in a loop.
    """
    while True:
        time.sleep(1)
        with open('/root/data.txt','r') as file:
            data_org = file.read()
        """
        Sign the SHA-256 digest of the data using the secure element.
        Returns the base64-encoded signature.
        """
        data = data_org.encode('utf-8')
        digest = bytearray(32)
        atcab_sha(len(data), data, digest)
        signature = bytearray(64)
        atcab_sign(0, digest, signature)
        signature_base64 = base64.b64encode(signature).decode('utf-8')
        payload = {
            "data": data_org,
            "signature": signature_base64
        }
        payload_json=json.dumps(payload)
        rc2=client.publish(TOPIC, payload_json, 1)
        if rc2==True:
            print("Published")
            print(f"Data published is:{payload_json}")
        else:
            print("Not able to publish")

def run():
    ecc608_init()
    client = connect_mqtt()
    try:
            publish(client)
    except KeyboardInterrupt:
            print("\nKeyboard interrupt received. Exiting...")
    finally:
            client.disconnect()

if __name__ == '__main__':
    run()

