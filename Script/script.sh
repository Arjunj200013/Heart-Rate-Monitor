#!/bin/sh

wpa_supplicant -Dnl80211 -iwlan0 -c /etc/wpa_supplicant.conf &
sleep 5
check_wifi() {
    wpa_state=$(wpa_cli status | grep wpa_state= | cut -d= -f2)
    [[ "$wpa_state" == "COMPLETED" ]]
}

check_ethernet() {
    ethtool_state=$(ethtool eth0 2>/dev/null | grep "Link detected" | cut -d: -f2)
    [[ "$ethtool_state" == " yes" ]]
}

connected=1

while true; do
    if check_wifi; then
        if [[ $connected -eq 1 ]]; then
            udhcpc -i wlan0
            sleep 3
            python3 /root/mqtt_pub.py &
            connected=0
        fi
        sleep 30
    elif check_ethernet; then
        if [[ $connected -eq 1 ]]; then
            udhcpc -i eth0
            sleep 3
            python3 /root/mqtt_pub.py &
            connected=0
        fi
        sleep 30
    else
        echo "No network connected"
        connected=1
    fi
    sleep 5
done
