#!/bin/bash

# Connectedhomeip Env Bootstrap
if [ -d "/home/ssf/workspace/matter_bridge/connectedhomeip/.environment" ]; then
  echo "/home/ssf/workspace/matter_bridge/connectedhomeip/.environment exist, skipping bootstrap..."
else
  cd "/home/ssf/workspace/matter_bridge/connectedhomeip"
  git submodule sync
  git submodule update --init --recursive
  source "/home/ssf/workspace/matter_bridge/connectedhomeip/scripts/bootstrap.sh"
  pip install -r "/home/ssf/workspace/matter_bridge/ameba-rtos/tools/requirements.txt"
  deactivate
fi

# Ameba Env Activate
cd "/home/ssf/workspace/matter_bridge/ameba-rtos"
source "/home/ssf/workspace/matter_bridge/ameba-rtos/env.sh"

# Connectedhomeip Env Activate
cd "/home/ssf/workspace/matter_bridge/connectedhomeip"
source "/home/ssf/workspace/matter_bridge/connectedhomeip/scripts/activate.sh"

# Additional Environment Configuration
cd "/home/ssf/workspace/matter_bridge/ameba-rtos-matter"
echo "/home/ssf/workspace/matter_bridge/ameba-rtos" > .PATH_TO_AMEBA_RTOS
export PATH="/home/ssf/workspace/matter_bridge/ameba-rtos-matter/tools/scripts:$PATH"
chmod u+x "/home/ssf/workspace/matter_bridge/ameba-rtos-matter/tools/scripts"/matter_*
