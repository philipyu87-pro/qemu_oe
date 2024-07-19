# 检查是否提供了足够的参数
if [ "$#" -ne 2 ]; then
    echo "Usage: $0 UUID VOLUME_PATH"
    exit 1
fi

# 读取参数
uuid=$1
volume=$2
echo ${uuid}

if [ ! -f ${volume} ];then
  echo "not exist ${volume}!\n"
  exit 1
fi

sec_volume="${volume%.qcow2}_enc.qcow2"
sh -x ./create_secret_xml.sh ${uuid} ${sec_volume}
secuuid=$(virsh secret-list |grep ${sec_volume}|cut -d " " -f2)

if [ ! -z ${secuuid} ];then
	virsh secret-undefine ${secuuid}
fi
virsh secret-define secxml_${uuid}.xml
sh -x secret_set.sh ${uuid} 
qemu-img convert -O qcow2 --object secret,id=sec0,data=${uuid} -o encrypt.format=luks,encrypt.key-secret=sec0,encrypt.cipher-alg=sm4,encrypt.cipher-mode=xts,encrypt.ivgen-alg=plain64,encrypt.hash-alg=sm3 ${volume}  ${sec_volume} 
if [  $? != 0 ];then
    echo "qemu-img convert sec img error!\n"
    exit 1
fi
sh -x ./create_domain_xml.sh ${uuid} ${sec_volume}
virsh define domain_${uuid}.xml
virsh start ${uuid}
