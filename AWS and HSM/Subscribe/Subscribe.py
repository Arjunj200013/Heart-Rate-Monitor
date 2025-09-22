import json
import base64
import binascii
from time import sleep
from AWSIoTPythonSDK.MQTTLib import AWSIoTMQTTClient
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec
from cryptography.hazmat.primitives.asymmetric.utils import encode_dss_signature
from cryptography.hazmat.backends import default_backend
from cryptography.exceptions import InvalidSignature

# Configuration Constants
CLIENT_ID = "your-client-id"
ENDPOINT = "your-endpoint.amazonaws.com"
ROOT_CA_PATH = "root-CA.crt"
PRIVATE_KEY_PATH = "private.key"
CERTIFICATE_PATH = "certificate.pem.crt"
TOPIC = "topic"
DATA_FILE_PATH = "data.txt"

# Public key (raw bytes, 64 bytes for SECP256R1 curve)
PUBKEY_RAW = b'\xa6\x94(x\x83\x1c\xb0\x08}\xbdz\xb9\xaa\xc0W\xcd\n~\xa4\xdd\xa0\x97\x9a\xa1\xea\xdbI\xa0\x13\xa5\x004A\xb8$O\x8eg^\x17\x95\x10\xc7\x08\x19\x8d$\x19\xd7\xc98\x03\xe2\x10\n\xd2Z\xf8\xa3~V\x1e\xb4\xfb'

def connect_mqtt():
    """Establish and return an AWS IoT MQTT client connection."""
    client = AWSIoTMQTTClient(CLIENT_ID)
    client.configureEndpoint(ENDPOINT, 443)
    client.configureCredentials(ROOT_CA_PATH, PRIVATE_KEY_PATH, CERTIFICATE_PATH)
    client.configureOfflinePublishQueueing(-1)  # Infinite offline Publish queueing
    client.configureDrainingFrequency(2)        # Draining: 2 Hz
    client.configureConnectDisconnectTimeout(30) # 30 sec
    client.configureMQTTOperationTimeout(15)     # 15 sec
    client.configureAutoReconnectBackoffTime(1, 32, 20)
    if client.connect():
        print("Connected to AWS IoT Core.")
    else:
        print("Connection failed.")
    return client

def verify_signature(data: str, signature_b64: str) -> bool:
    """Verify ECDSA signature for the given data using the provided public key."""
    signature = base64.b64decode(signature_b64)
    data_bytes = data.encode('utf-8')
    pubkey_bytes = b'\x04' + PUBKEY_RAW  # Uncompressed point format
    public_key = ec.EllipticCurvePublicKey.from_encoded_point(ec.SECP256R1(), pubkey_bytes)
    r = int.from_bytes(signature[:32], byteorder='big')
    s = int.from_bytes(signature[32:], byteorder='big')
    der_signature = encode_dss_signature(r, s)
    try:
        public_key.verify(der_signature, data_bytes, ec.ECDSA(hashes.SHA256()))
        return True
    except InvalidSignature:
        return False

def on_message(client, userdata, msg):
    """Callback for handling incoming MQTT messages."""
    print(f"Received message on topic: {msg.topic}")
    payload = json.loads(msg.payload.decode())
    data = payload.get("data", "")
    signature_b64 = payload.get("signature", "")

    if signature_b64 and verify_signature(data, signature_b64):
        print("Signature is valid.")
        write_data_to_file(DATA_FILE_PATH, data)
    else:
        print("Signature is INVALID or missing.")
        write_data_to_file(DATA_FILE_PATH, "0 0 0.0")

def write_data_to_file(filepath: str, data: str):
    """Write the given data to a file."""
    with open(filepath, "w") as file:
        file.write(data)

def subscribe(client: AWSIoTMQTTClient):
    """Subscribe to the specified MQTT topic."""
    if client.subscribe(TOPIC, 1, on_message):
        print(f"Subscribed to topic: {TOPIC}")
    else:
        print("Subscription failed.")

def main():
    client = connect_mqtt()
    subscribe(client)
    try:
        while True:
            sleep(1)
    except KeyboardInterrupt:
        print("Disconnecting...")
    finally:
        client.disconnect()

if __name__ == '__main__':
    main()
