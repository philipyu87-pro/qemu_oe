#!/bin/sh
if [ "$#" -ne 1 ]; then
    echo "Usage: $0 UUID"
    exit 1
fi

# 读取参数
uuid=$1
seuuid=`echo -n ${uuid} |base64`
echo ${seuuid} >/tmp/${uuid}
virsh secret-set-value ${uuid} --file /tmp/${uuid}
