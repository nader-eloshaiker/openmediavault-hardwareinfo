#!/usr/bin/env dash
#
# This file is part of openmediavault-hardwareinfo.
#
# openmediavault-hardwareinfo is free software: you can redistribute it
# and/or modify it under the terms of the GNU General Public License as
# published by the Free Software Foundation, either version 3 of the
# License, or any later version.
#
# openmediavault-hardwareinfo is distributed in the hope that it will be
# useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
# Public License for more details.
#
# You should have received a copy of the GNU General Public License along
# with openmediavault-hardwareinfo. If not, see
# <http://www.gnu.org/licenses/>.

set -e

# Defaults live only in the datamodel (conf.service.hardwareinfo.json).
if ! omv-confdbadm exists "conf.service.hardwareinfo"; then
	omv-confdbadm read --defaults "conf.service.hardwareinfo" | \
		omv-confdbadm update "conf.service.hardwareinfo" -
fi

exit 0
