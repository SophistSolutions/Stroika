export StroikaSourceRoot	:=	$(abspath ../../)/

DEFAULT_GOAL := help

STROIKA_VERSION=$(shell tr -d '\r' < ../../STROIKA_VERSION | xargs echo -n)
STROIKA_VERSION_Final=$(shell ${StroikaSourceRoot}Build/Scripts/ExtractVersionInformation ../../STROIKA_VERSION FinalBuild)

DETECTED_HOST_OS=$(shell ${StroikaSourceRoot}Build/Scripts/DetectedHostOS)
# as SharedMakeVariables-Default.mk's, which this does not include
StroikaHostOSNames:=$(shell ${StroikaSourceRoot}Build/Scripts/HostOSMatches --list)

BUILD_DEV_IMAGES?=1

INSTALL_QUASAR?=1

# Each image builds afresh: docker build reuses a cached step - an apt-get install, a Visual Studio install - whenever its
# Dockerfile line is unchanged, so a rebuilt image would never get newer packages. USE_DOCKER_BUILD_CACHE=1 reuses them, for
# trying out a change to a Dockerfile. Not --pull: the Cygwin, MSYS, regression-tests and Stroika-Dev images build FROM
# images built here just before, which --pull would replace with the ones published on Docker Hub.
USE_DOCKER_BUILD_CACHE?=0
ifeq (${USE_DOCKER_BUILD_CACHE},1)
DOCKER_BUILD_CACHE_ARGS=
else
DOCKER_BUILD_CACHE_ARGS=--no-cache
endif

help:
	@echo "make docker-images to create the docker images on your computer"
	@echo "    (each built afresh; USE_DOCKER_BUILD_CACHE=1 reuses docker's cached steps, for trying out a Dockerfile change)"
	@echo
	@echo "to run the image, use:"
	@echo "    docker run -it sophistsolutionsinc/stroika-buildvm-ubuntu2004-small   OR"
	@echo "    docker run -it sophistsolutionsinc/stroika-buildvm-ubuntu2004-regression-tests   ETC"
	@echo
	@echo "n.b. you may need to use (add to run command)"
	@echo "    --security-opt seccomp=unconfined"
	@echo "to run debugger (ptrace/address randomization disable, or for debug builds that use sanitizers)"
	@echo
	@echo "And first thing when you run docker image, cat /Getting-Started-With-Stroika.md"

### NOTE - if you see Invoke-WebRequest : The remote name could not be resolved:...
### see https://github.com/SophistSolutions/Stroika/issues/876
### and add to docker desktop app config dns... setting 8.8.8.8


# Was originally mostly for https://github.com/SophistSolutions/Stroika/issues/876, but better workaround in ReadMe.md file.
EXTRA_DOCKER_BUILD_ARGS=
ifneq ($(filter Windows,$(StroikaHostOSNames)),)
#
# to build this you may need  --storage-opts "size 100GB", but that currently doesn't work with build, so set
# in docker windows configuration settings (can get from docker gui - settings/Docker Engine)
#EXTRA_DOCKER_BUILD_ARGS= --storage-opts "size 100GB" 
#
# Docker's Hyper-V isolation (its default on Windows 10 and 11) gives each build step 1 GB of memory: too little for the
# Edge WebView2 installer (Windows-VS2k22/Dockerfile), which then fails to unpack its package (0x80040902; WebView2 159,
# 2026-12). Process isolation (Windows Server, so GitHub's runners) sets no such limit.
ifeq ($(shell docker info --format "{{.Isolation}}" 2>/dev/null),hyperv)
EXTRA_DOCKER_BUILD_ARGS+= --memory 4g
endif
endif





## NOTE: Since these can be slow/big, the IMAGES arg can be given on the commandline to override this
ifeq (${DETECTED_HOST_OS},Linux)
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2204-small
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2404-small
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2604-small
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2610-small
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests
IMAGES+= sophistsolutionsinc/stroika-buildvm-ubuntu2610-regression-tests
ifeq (${BUILD_DEV_IMAGES},1)
IMAGES+= sophistsolutionsinc/stroika-dev
IMAGES+= sophistsolutionsinc/stroika-dev-2204
IMAGES+= sophistsolutionsinc/stroika-dev-2404
IMAGES+= sophistsolutionsinc/stroika-dev-2604
IMAGES+= sophistsolutionsinc/stroika-dev-2610
endif
endif

ifneq ($(filter Windows,$(StroikaHostOSNames)),)
IMAGES+= sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k22
IMAGES+= sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k22
IMAGES+= sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k26
IMAGES+= sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k26
endif

build-images:
	${MAKE} --no-print-directory ${IMAGES}


## Detailed recipies for each image type
sophistsolutionsinc/stroika-buildvm-ubuntu2204-small:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2204-Small/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2204-small .

sophistsolutionsinc/stroika-buildvm-ubuntu2404-small:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2404-Small/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2404-small .

sophistsolutionsinc/stroika-buildvm-ubuntu2604-small:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2604-Small/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2604-small .

sophistsolutionsinc/stroika-buildvm-ubuntu2610-small:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2610-Small/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2610-small .

sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests:
	@# Sadly docker build doesn't work with symbolic links
	@cp ${StroikaSourceRoot}Build/Scripts/BuildGCC Ubuntu2204-RegressionTests/BuildGCC
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2204-RegressionTests/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests .
	@rm -f Ubuntu2204-RegressionTests/BuildGCC

sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2404-RegressionTests/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests .

sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2604-RegressionTests/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests .

sophistsolutionsinc/stroika-buildvm-ubuntu2610-regression-tests:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Ubuntu2610-RegressionTests/Dockerfile -t sophistsolutionsinc/stroika-buildvm-ubuntu2610-regression-tests .

# Default to ltsc2025, but github actions override to set to ltsc2022 cuz else run out of disk space --LGP 2025-05-16
# On Windows 10, you may need to use:
#     make build-images WINDOWS_BASE_IMAGE=mcr.microsoft.com/windows/servercore:ltsc2019
WINDOWS_BASE_IMAGE?=mcr.microsoft.com/windows/servercore:ltsc2025
sophistsolutionsinc/stroika-buildvm-windows-vs2k22:
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-VS2k22/Dockerfile --build-arg BASE_IMAGE=${WINDOWS_BASE_IMAGE} -t $@ .

sophistsolutionsinc/stroika-buildvm-windows-vs2k26:
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-VS2k26/Dockerfile --build-arg BASE_IMAGE=${WINDOWS_BASE_IMAGE} -t $@ .

sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k22:		sophistsolutionsinc/stroika-buildvm-windows-vs2k22
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-Cygwin/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-vs2k22 --build-arg INSTALL_QUASAR=${INSTALL_QUASAR} -t $@ .

sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k22:		sophistsolutionsinc/stroika-buildvm-windows-vs2k22
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-MSYS/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-vs2k22 --build-arg INSTALL_QUASAR=${INSTALL_QUASAR} -t $@ .

sophistsolutionsinc/stroika-buildvm-windows-cygwin-vs2k26:		sophistsolutionsinc/stroika-buildvm-windows-vs2k26
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-Cygwin/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-vs2k26 --build-arg INSTALL_QUASAR=${INSTALL_QUASAR} -t $@ .

sophistsolutionsinc/stroika-buildvm-windows-msys-vs2k26:		sophistsolutionsinc/stroika-buildvm-windows-vs2k26
	docker build ${DOCKER_BUILD_CACHE_ARGS} ${EXTRA_DOCKER_BUILD_ARGS} -f Windows-MSYS/Dockerfile --build-arg BASE_IMAGE=sophistsolutionsinc/stroika-buildvm-windows-vs2k26 --build-arg INSTALL_QUASAR=${INSTALL_QUASAR} -t $@ .


sophistsolutionsinc/stroika-dev:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Stroika-Dev/Dockerfile -t sophistsolutionsinc/stroika-dev .

sophistsolutionsinc/stroika-dev-2204:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Stroika-Dev/Dockerfile -t sophistsolutionsinc/stroika-dev-2204 --build-arg BASED_ON_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2204-regression-tests .

sophistsolutionsinc/stroika-dev-2404:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Stroika-Dev/Dockerfile -t sophistsolutionsinc/stroika-dev-2404 --build-arg BASED_ON_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2404-regression-tests .

sophistsolutionsinc/stroika-dev-2604:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Stroika-Dev/Dockerfile -t sophistsolutionsinc/stroika-dev-2604 --build-arg BASED_ON_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2604-regression-tests .

sophistsolutionsinc/stroika-dev-2610:
	docker build ${DOCKER_BUILD_CACHE_ARGS} -f Stroika-Dev/Dockerfile -t sophistsolutionsinc/stroika-dev-2610 --build-arg BASED_ON_IMAGE=sophistsolutionsinc/stroika-buildvm-ubuntu2610-regression-tests .


# Each Stroika-Dev container's sshd host keys, kept on the host so they survive recreating the container - see
# stroika-dev-entrypoint.sh. Not under /Sandbox: every container mounts that, and could read the others' private keys.
STROIKA_DEV_HOST_KEYS_DIR?=${HOME}/.local/state/stroika-dev-containers

# Each Stroika-Dev container's memory limit, with no swap beyond it: a build that outgrows it has one compiler killed in
# that container, rather than every build and VM on the host swapping until it stalls. A running container's limit can be
# changed without a restart: docker update --memory <size> --memory-swap <size> <name>.
STROIKA_DEV_CONTAINER_MEMORY?=24g

# --init: Docker's init is each container's PID 1, and reaps what is orphaned into it. The entrypoint ends by exec'ing
# sudo sshd -D, which waits only for its own child - as PID 1, every ssh connection left a zombie, holding a PID against
# the container's pids.max.
stroika-dev-containers:
ifeq (${DETECTED_HOST_OS},Linux)
	for i in Stroika-Dev Stroika-Dev-2204 Stroika-Dev-2404 Stroika-Dev-2604 Stroika-Dev-2610; do mkdir -p ${STROIKA_DEV_HOST_KEYS_DIR}/$$i && chmod 700 ${STROIKA_DEV_HOST_KEYS_DIR}/$$i; done
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=Stroika-Dev CONTAINER_IMAGE=sophistsolutionsinc/stroika-dev INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish 10022:22 --restart=unless-stopped --memory ${STROIKA_DEV_CONTAINER_MEMORY} --memory-swap ${STROIKA_DEV_CONTAINER_MEMORY} -v ${STROIKA_DEV_HOST_KEYS_DIR}/Stroika-Dev:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=Stroika-Dev-2204 CONTAINER_IMAGE=sophistsolutionsinc/stroika-dev-2204 INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish 10422:22 --restart=unless-stopped --memory ${STROIKA_DEV_CONTAINER_MEMORY} --memory-swap ${STROIKA_DEV_CONTAINER_MEMORY} -v ${STROIKA_DEV_HOST_KEYS_DIR}/Stroika-Dev-2204:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=Stroika-Dev-2404 CONTAINER_IMAGE=sophistsolutionsinc/stroika-dev-2404 INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish 10522:22 --restart=unless-stopped --memory ${STROIKA_DEV_CONTAINER_MEMORY} --memory-swap ${STROIKA_DEV_CONTAINER_MEMORY} -v ${STROIKA_DEV_HOST_KEYS_DIR}/Stroika-Dev-2404:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=Stroika-Dev-2604 CONTAINER_IMAGE=sophistsolutionsinc/stroika-dev-2604 INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish 10622:22 --restart=unless-stopped --memory ${STROIKA_DEV_CONTAINER_MEMORY} --memory-swap ${STROIKA_DEV_CONTAINER_MEMORY} -v ${STROIKA_DEV_HOST_KEYS_DIR}/Stroika-Dev-2604:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment
	cd ${StroikaSourceRoot} && SANDBOX_FROM=/Sandbox CONTAINER_NAME=Stroika-Dev-2610 CONTAINER_IMAGE=sophistsolutionsinc/stroika-dev-2610 INCLUDE_EXTRA_PERSONAL_MOUNT_FILES=1 EXTRA_DOCKER_ARGS="--init --publish 10822:22 --restart=unless-stopped --memory ${STROIKA_DEV_CONTAINER_MEMORY} --memory-swap ${STROIKA_DEV_CONTAINER_MEMORY} -v ${STROIKA_DEV_HOST_KEYS_DIR}/Stroika-Dev-2610:/etc/ssh/persistent-host-keys" ECHO_DOCKER_COMMANDS=1 ACTUAL_RUN_CMD="/usr/local/bin/stroika-dev-entrypoint.sh" Build/Scripts/RunInDockerEnvironment
endif

start-stroika-dev-containers:
ifeq (${DETECTED_HOST_OS},Linux)
	for i in Stroika-Dev Stroika-Dev-2204 Stroika-Dev-2404 Stroika-Dev-2604 Stroika-Dev-2610; do docker start $$i; done
endif


tag-images:
	for image in ${IMAGES}; do \
		docker tag $${image} $${image}:v3; \
	done
ifeq ($(STROIKA_VERSION_Final),true)
	for image in ${IMAGES}; do  \
		docker tag $${image} $${image}:${STROIKA_VERSION}; \
	done
endif


push-images:
	#if you get errors doing this (permission denied) make sure you ran docker login (as sophists - else no permission to push these)
	for image in ${IMAGES}; do \
		docker push $${image}:latest; \
		docker push $${image}:v3; \
	done
ifeq ($(STROIKA_VERSION_Final),true)
	for image in ${IMAGES}; do  \
		docker push $${image}:${STROIKA_VERSION}; \
	done
endif


# Removes the dev containers, and every tag of each image (latest, plus tag-images' v3 and a release's version). What is
# already gone is skipped, so it is safe to run again.
clean-images:
ifeq (${DETECTED_HOST_OS},Linux)
	for i in Stroika-Dev Stroika-Dev-2204 Stroika-Dev-2404 Stroika-Dev-2604 Stroika-Dev-2610 ; do \
		if docker container inspect $$i >/dev/null 2>&1; then docker stop $$i && docker rm $$i; fi; \
	done
	for i in stroika-dev-2204 stroika-dev-2404 stroika-dev-2604 stroika-dev-2610 stroika-dev; do \
		refs=$$(docker images --format '{{.Repository}}:{{.Tag}}' sophistsolutionsinc/$$i | grep -v ':<none>$$'); \
		if [ -n "$$refs" ]; then docker rmi -f $$refs; fi; \
	done
endif
	for image in ${IMAGES}; do \
		refs=$$(docker images --format '{{.Repository}}:{{.Tag}}' $${image} | grep -v ':<none>$$'); \
		if [ -n "$$refs" ]; then docker rmi -f $$refs; fi; \
	done

