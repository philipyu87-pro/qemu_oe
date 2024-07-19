#uuid=$(uuidgen)
#sh -x ./createsecvm.sh $uuid /home/1.img
uuid=$(uuidgen)
volume="openEuler-22.03-LTS-SP3-x86_64.qcow2"
if [ ! -e /usr/bin/curl ];then
	yum install curl -y
fi
if [ ! -e ${volume} ];then
    curl -C - -O -fsSL https://repo.openeuler.org/openEuler-22.03-LTS-SP3/virtual_machine_img/x86_64/openEuler-22.03-LTS-SP3-x86_64.qcow2.xz
    if [ ! -e /usr/bin/xz ];then
	yum instlal xz -y 
    fi
    xz -d openEuler-22.03-LTS-SP3-x86_64.qcow2.xz
fi

sh -x ./createsecvm.sh $uuid `pwd`/openEuler-22.03-LTS-SP3-x86_64.qcow2

