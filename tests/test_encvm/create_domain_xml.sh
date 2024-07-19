#!/bin/bash


# 检查是否提供了足够的参数
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 UUID VOLUME_PATH"
    exit 1
fi

# 读取参数
UUID=$1
VOLUME=$2

# 指定模板文件和输出文件
TEMPLATE_FILE="vm_kvm.xml"
OUTPUT_FILE="domain_${UUID}.xml"

# 读取模板文件并替换占位符，然后写入到新的文件
sed "s|\${uuid}|${UUID}|g; s|\${volume}|${VOLUME}|g" $TEMPLATE_FILE > $OUTPUT_FILE

echo "Output written to $OUTPUT_FILE"

