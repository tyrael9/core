# Copyright (C) 2005-2011 MaNGOS <http://getmangos.com/>
# Copyright (C) 2009-2011 MaNGOSZero <https://github.com/mangos/zero>
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program; if not, write to the Free Software
# Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

set(EXECUTABLE_NAME mangosd)
set(EXECUTABLE_SRCS
  CliRunnable.h
  Master.h
  WorldRunnable.h
  CliRunnable.cpp
  Main.cpp
  Master.cpp
  WorldRunnable.cpp
  remote/RemoteAccess/RASocket.h
  remote/RemoteAccess/RASocket.cpp
  remote/soap/MaNGOSsoap.h
  remote/soap/MaNGOSsoap.cpp
)

if(WIN32)
  list(APPEND EXECUTABLE_SRCS
    mangosd.rc
  )
endif()

include_directories(
  ${CMAKE_SOURCE_DIR}/src/framework
  ${CMAKE_SOURCE_DIR}/src/game
  ${CMAKE_SOURCE_DIR}/src/game/AI
  ${CMAKE_SOURCE_DIR}/src/game/Anticheat
  ${CMAKE_SOURCE_DIR}/src/game/AuctionHouse
  ${CMAKE_SOURCE_DIR}/src/game/Battlegrounds
  ${CMAKE_SOURCE_DIR}/src/game/Chat
  ${CMAKE_SOURCE_DIR}/src/game/Commands
  ${CMAKE_SOURCE_DIR}/src/game/Database
  ${CMAKE_SOURCE_DIR}/src/game/Group
  ${CMAKE_SOURCE_DIR}/src/game/Guild
  ${CMAKE_SOURCE_DIR}/src/game/Handlers
  ${CMAKE_SOURCE_DIR}/src/game/LFG
  ${CMAKE_SOURCE_DIR}/src/game/Mail
  ${CMAKE_SOURCE_DIR}/src/game/Maps
  ${CMAKE_SOURCE_DIR}/src/game/Maps/Pool
  ${CMAKE_SOURCE_DIR}/src/game/Movement
  ${CMAKE_SOURCE_DIR}/src/game/Movement/spline
  ${CMAKE_SOURCE_DIR}/src/game/Objects
  ${CMAKE_SOURCE_DIR}/src/game/OutdoorPvP
  ${CMAKE_SOURCE_DIR}/src/game/PlayerBots
  ${CMAKE_SOURCE_DIR}/src/game/Server
  ${CMAKE_SOURCE_DIR}/src/game/Server/Protocol
  ${CMAKE_SOURCE_DIR}/src/game/Spells
  ${CMAKE_SOURCE_DIR}/src/game/Threat
  ${CMAKE_SOURCE_DIR}/src/game/Transports
  ${CMAKE_SOURCE_DIR}/src/game/vmap
  ${MYSQL_INCLUDE_DIR}
  ${OPENSSL_INCLUDE_DIR}
)

if(WIN32)
  include_directories(
    ${CMAKE_SOURCE_DIR}/dep/windows/include
  )
endif()

# Display some debug informations at server startup
set_directory_properties(PROPERTIES COMPILE_DEFINITIONS "${DEFINITIONS}")

function(configure_mangosd_target target_name game_library_target)
  mangos_target_flags(${target_name})

  if(USE_SCRIPTS)
    target_link_libraries(${target_name}
      ${game_library_target}
      scripts
      shared
      framework
      g3dlite
      gsoap
    )
  else()
    target_link_libraries(${target_name}
      ${game_library_target}
      shared
      framework
      g3dlite
      gsoap
    )
  endif()

  if(WIN32)
    target_link_libraries(${target_name}
      optimized ${MYSQL_LIBRARY}
      optimized ${OPENSSL_LIBRARIES}
      debug ${MYSQL_DEBUG_LIBRARY}
      debug ${OPENSSL_DEBUG_LIBRARIES}
    )
    if(MINGW)
      target_link_libraries(${target_name}
        -lws2_32
      )
    endif()
    if(PLATFORM MATCHES X86)
      target_link_libraries(${target_name})
    endif()
  endif()

  if(UNIX)
    target_link_libraries(${target_name}
      ${MYSQL_LIBRARY}
      ${OPENSSL_LIBRARIES}
      ${OPENSSL_EXTRA_LIBRARIES}
    )
  endif()

  set(target_link_flags "")
  if(UNIX)
    set(target_link_flags "-pthread ${target_link_flags} -rdynamic")
  endif()
  if(APPLE)
    set(target_link_flags "-framework Carbon ${target_link_flags}")
  endif()
  set_target_properties(${target_name} PROPERTIES LINK_FLAGS "${target_link_flags}")
endfunction()

# The installed production daemon is always built without simulator startup,
# fixture APIs or the Core-backed simulator sources.
add_executable(${EXECUTABLE_NAME} ${EXECUTABLE_SRCS})
configure_mangosd_target(${EXECUTABLE_NAME} game)

# Trusted CI opts into a separate, non-installed host. Its fixture archive is
# linked before the ordinary Core dependency chain; installed production mangosd
# never receives simulator compile definitions, even when both targets are built.
if(BUILD_PARTYBOT_CORE_SIMULATOR)
  set(PARTYBOT_SIMULATOR_EXECUTABLE_NAME mangosd-simulator)
  add_executable(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} ${EXECUTABLE_SRCS})
  target_compile_definitions(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME}
    PRIVATE PARTYBOT_CORE_SIMULATOR=1
  )
  # Link fixture code first, then keep the production Core archive/dependency order.
  # game has references into scripts/shared/framework, so it must precede those archives.
  target_link_libraries(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} PRIVATE partybot_simulator)
  configure_mangosd_target(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} game)
  set_target_properties(${PARTYBOT_SIMULATOR_EXECUTABLE_NAME} PROPERTIES
    FOLDER "Test Hosts"
  )
endif()

install(TARGETS ${EXECUTABLE_NAME} DESTINATION ${BIN_DIR})
install(FILES run-mangosd DESTINATION ${BIN_DIR})
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/mangosd.conf.dist.in ${CMAKE_CURRENT_BINARY_DIR}/mangosd.conf.dist)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/mangosd.conf.dist DESTINATION ${CONF_DIR})

if(WIN32 AND MSVC)
  install(FILES $<TARGET_PDB_FILE:${EXECUTABLE_NAME}> DESTINATION ${BIN_DIR} OPTIONAL)
endif()
