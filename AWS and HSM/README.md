## Get started

To get the public key of HSM:

```bash
python3 test_ecc.py
```

Publish of data to AWS IoT:

```bash
python3 mqtt_pub.py
```
Note: Both test_ecc.py and mqtt_pub.py should run at target

For Subscribe the data from AWS IoT:

```bash
python3 Subscribe.py
```

