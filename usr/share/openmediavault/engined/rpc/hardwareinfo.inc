<?php
/**
 * This file is part of openmediavault-hardwareinfo.
 *
 * openmediavault-hardwareinfo is free software: you can redistribute it
 * and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the
 * License, or any later version.
 *
 * openmediavault-hardwareinfo is distributed in the hope that it will be
 * useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with openmediavault-hardwareinfo. If not, see
 * <http://www.gnu.org/licenses/>.
 */

/**
 * Hardware information for the web UI. The facts come from the helper
 * /usr/sbin/hardwareinfo (read-only, JSON); this service only words them.
 * Every method is for administrators only. Device names, labels and model
 * strings come from hardware and firmware, so they are untrusted text:
 * the pages show them only in `text` cells.
 */
class OMVRpcServiceHardwareInfo extends \OMV\Rpc\ServiceAbstract
{
	const HELPER = "/usr/sbin/hardwareinfo";
	const HELPER_TIMEOUT = 60;
	const OUTPUT_MAX_BYTES = 16777216;
	const SETTINGS = ["showserials"];
	// Where people report hardware that the pages show wrongly (beta).
	const REPORT_URL = "https://github.com/nader-eloshaiker/openmediavault-hardwareinfo/issues/new?template=hardware.yml";

	private $cache = [];

	public function getName()
	{
		return "HardwareInfo";
	}

	public function initialize()
	{
		$this->registerMethod("getSettings");
		$this->registerMethod("setSettings");
		$this->registerMethod("refresh");
		$this->registerMethod("getOverview");
		$this->registerMethod("getFindings");
		$this->registerMethod("getReport");
		// Only through OMV's /download route (download.php), which is
		// what the Report page's button calls.
		$this->registerMethod("getRecording", NULL, ["allowlist" => ["download"]]);
		$this->registerMethod("getProcessor");
		$this->registerMethod("getProcessorLive");
		$this->registerMethod("getMemory");
		$this->registerMethod("getMemoryModules");
		$this->registerMethod("getMemoryLive");
		$this->registerMethod("getGraphics");
		$this->registerMethod("getPcie");
		$this->registerMethod("getStorageControllers");
		$this->registerMethod("getStorageDevices");
		$this->registerMethod("getNetwork");
		$this->registerMethod("getUsb");
		$this->registerMethod("getSensors");
		$this->registerMethod("getSystem");
		$this->registerMethod("getOtherDevices");
		$this->registerMethod("getSummary");
		$this->registerMethod("getCoreBars");
		$this->registerMethod("getGauges");
	}

	// ------------------------------------------------------------ settings

	public function getSettings($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$db = \OMV\Config\Database::getInstance();
		return $db->getAssoc("conf.service.hardwareinfo");
	}

	public function setSettings($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$this->validateMethodParams($params, "rpc.hardwareinfo.setsettings");
		$db = \OMV\Config\Database::getInstance();
		$object = $db->get("conf.service.hardwareinfo");
		// Only the known fields; the schema validator allows extra keys.
		$object->setAssoc(array_intersect_key($params,
			array_flip(self::SETTINGS)));
		$db->set($object);
		return $object->getAssoc();
	}

	/**
	 * Read the hardware again (after a card or a module was added).
	 */
	public function refresh($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$this->helper(["inventory"], TRUE);
		return NULL;
	}

	// ------------------------------------------------------------ overview

	/**
	 * Overview page: rows {group, property, value}.
	 */
	public function getOverview($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$sys = $inv['system'] ?? [];
		$rows = [];
		$this->add($rows, gettext("This plugin"), gettext("Status"),
			gettext("Beta, tested on only a few machines so far. If a page shows your hardware wrongly, or leaves something out, follow the steps at the top of the Report page."));
		if (!empty($inv['plugin_version'])) {
			$this->add($rows, gettext("This plugin"), gettext("Version"), $inv['plugin_version']);
		}
		$g = gettext("Machine");
		$this->add($rows, $g, gettext("Model"), $this->machineName($inv));
		if (!empty($sys['virt'])) {
			$this->add($rows, $g, gettext("Virtual machine"),
				sprintf(gettext("Yes (%s). Values come from the hypervisor."),
				$sys['virt']));
		}
		$this->add($rows, $g, gettext("Processor"), $this->cpuSummary($inv));
		$this->add($rows, $g, gettext("Memory"), $this->memorySummary($inv));
		$gpus = array_filter($inv['graphics'] ?? [], function($gpu) {
			return !empty($gpu['integrated']) && empty($gpu['display_only']) &&
				($gpu['kind'] ?? "gpu") === "gpu";
		});
		$this->add($rows, $g, gettext("Integrated graphics"), empty($gpus) ?
			gettext("None") : implode(", ", array_map(function($gpu) {
				return $gpu['name'] ?? $gpu['card'];
			}, $gpus)));
		$npus = array_filter($inv['graphics'] ?? [], function($gpu) {
			return ($gpu['kind'] ?? "") === "npu";
		});
		if (!empty($npus)) {
			$this->add($rows, $g, gettext("AI accelerator"), implode(", ", array_map(function($gpu) {
				return $gpu['name'] ?? $gpu['card'];
			}, $npus)));
		}
		$cards = array_filter($inv['graphics'] ?? [], function($gpu) {
			return empty($gpu['integrated']);
		});
		if (!empty($cards)) {
			$this->add($rows, $g, gettext("Graphics cards"), implode(", ",
				array_map(function($gpu) {
					return $gpu['name'] ?? $gpu['card'];
				}, $cards)));
		}
		$ctrls = [];
		foreach ($inv['storage']['controllers'] ?? [] as $c) {
			$ctrls[] = $this->controllerName($inv, $c);
		}
		$this->add($rows, $g, gettext("Storage controllers"),
			implode(", ", array_unique($ctrls)));
		$nics = [];
		foreach ($inv['network'] ?? [] as $nic) {
			$nics[] = $nic['ifname'] . (!empty($nic['max_mbps']) ?
				" (" . $this->mbps($nic['max_mbps']) . ")" : "");
		}
		$this->add($rows, $g, gettext("Network"), implode(", ", $nics));
		$this->add($rows, $g, gettext("Firmware"), $this->firmwareSummary($sys));
		$this->add($rows, $g, gettext("Kernel"), $sys['kernel'] ?? NULL);
		$this->add($rows, $g, gettext("Debian"), $sys['debian'] ?? NULL);
		return $rows;
	}

	/**
	 * Findings: rows {level, finding, detail}, warnings first.
	 */
	public function getFindings($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$rows = [];
		foreach ($this->helper(["findings"])['findings'] ?? [] as $f) {
			$text = $this->findingText($f);
			if ($text === NULL) {
				continue;
			}
			// The level is a key; the page maps it to a coloured chip.
			$rows[] = ["level" => ($f['level'] ?? "") === "warning" ? "warning" : "info",
				"sort" => ($f['level'] ?? "") === "warning" ? 0 : 1,
				"finding" => $text[0], "detail" => $text[1]];
		}
		usort($rows, function($a, $b) {
			return $a['sort'] <=> $b['sort'];
		});
		if (empty($rows)) {
			$rows[] = ["level" => "ok", "sort" => 2,
				"finding" => gettext("No problems found."), "detail" => ""];
		}
		return $rows;
	}

	/**
	 * A full recording (`hardwareinfo record --live`) as a file download,
	 * through OMV's /download route, so testers need no shell. The
	 * helper blanks serials, UUIDs and MAC addresses before it writes.
	 */
	public function getRecording($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		[$status, $out] = $this->runHelper([self::HELPER, "record", "--live"]);
		$out = trim($out);
		// The recording is gzip in base64: nothing else may go out.
		if ($status !== 0 || $out === "" || !preg_match('#^[A-Za-z0-9+/=]+$#', $out)) {
			throw new \OMV\Exception(gettext("The hardware helper failed."));
		}
		return ["filename" => "hardwareinfo-record.txt", "content" => $out . "\n",
			"headers" => ["Content-Type" => "text/plain"]];
	}

	/**
	 * A plain-text report of every page, for forum posts. Serial numbers
	 * and MAC addresses are always left out.
	 */
	public function getReport($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$this->forceHideSerials = TRUE;
		$out = [gettext("Hardware report") . " (openmediavault-hardwareinfo, beta)", "",
			gettext("This plugin is a beta. To report hardware that it shows wrongly or leaves out:"),
			"  1. " . gettext("Click the copy button above this report."),
			"  2. " . gettext("Open this address and paste the report into the form:"),
			"     " . self::REPORT_URL,
			"  3. " . gettext("Tell what is wrong, and what the correct value is."),
			gettext("This report leaves out serials and MAC addresses."),
			gettext("If you are asked for a full recording, click \"Download full recording\" below this report, and attach the file to the form."), ""];
		$section = function($title, $rows, $cols) use (&$out) {
			$out[] = "== " . $title;
			$last = NULL;
			foreach ($rows as $row) {
				if (isset($row['group']) && $row['group'] !== $last) {
					$out[] = "-- " . $row['group'];
					$last = $row['group'];
				}
				$parts = [];
				foreach ($cols as $c) {
					$v = $row[$c] ?? "";
					if (is_array($v)) {
						$v = $v['text'] ?? ($v['value'] ?? "");
					}
					if ($v !== "" && $v !== NULL) {
						$parts[] = $v;
					}
				}
				if (!empty($parts)) {
					$out[] = "  " . implode(" | ", $parts);
				}
			}
			$out[] = "";
		};
		$ctx = $context;
		$section(gettext("Overview"), $this->getOverview([], $ctx), ["property", "value"]);
		$levels = ["warning" => gettext("Warning"), "info" => gettext("Note"), "ok" => gettext("OK")];
		$section(gettext("Findings"), array_map(function($f) use ($levels) {
			$f['level'] = $levels[$f['level']] ?? $f['level'];
			return $f;
		}, $this->getFindings([], $ctx)), ["level", "finding", "detail"]);
		$section(gettext("Processor"), $this->getProcessor([], $ctx), ["property", "value"]);
		$section(gettext("Memory"), $this->getMemory([], $ctx), ["property", "value"]);
		$section(gettext("Memory modules"), $this->getMemoryModules([], $ctx),
			["slot", "size", "type", "speed", "rated", "maker", "part", "details"]);
		$section(gettext("Graphics"), $this->getGraphics([], $ctx), ["gpu", "property", "value"]);
		$section(gettext("PCIe"), $this->getPcie([], $ctx),
			["addr", "device", "driver", "link", "capable", "slot", "note"]);
		$section(gettext("Storage controllers"), $this->getStorageControllers([], $ctx),
			["controller", "kind", "driver", "link", "ports"]);
		$section(gettext("Disks"), $this->getStorageDevices([], $ctx),
			["disk", "model", "connection", "link", "ceiling"]);
		$section(gettext("Network"), $this->getNetwork([], $ctx),
			["ifname", "adapter", "driver", "link", "pcie", "details"]);
		$section(gettext("USB"), $this->getUsb([], $ctx),
			["port", "device", "kind", "speed", "driver"]);
		$section(gettext("Sensors"), $this->getSensors([], $ctx),
			["part", "sensor", "value", "limits"]);
		$section(gettext("System"), $this->getSystem([], $ctx), ["property", "value"]);
		$section(gettext("Other devices"), $this->getOtherDevices([], $ctx),
			["device", "kind", "driver", "where"]);
		$text = implode("\n", $out);
		// Belt and braces: no MAC address leaves the machine this way.
		return preg_replace('/\b([0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}\b/',
			"xx:xx:xx:xx:xx:xx", $text);
	}

	private $forceHideSerials = FALSE;

	// ------------------------------------------------------------ processor

	public function getProcessor($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$cpu = $inv['cpu'] ?? [];
		$rows = [];
		$g = gettext("Identity");
		$this->add($rows, $g, gettext("Model"), $cpu['model'] ?? ($cpu['bios_model'] ?? NULL));
		$this->add($rows, $g, gettext("Vendor"), $cpu['vendor'] ?? NULL);
		$this->add($rows, $g, gettext("Architecture"), $cpu['arch'] ?? NULL);
		$this->add($rows, $g, gettext("Socket"), $cpu['socket'] ?? NULL);
		if (isset($cpu['family'])) {
			$this->add($rows, $g, gettext("Family, model, stepping"),
				implode(", ", array_filter([$cpu['family'] ?? NULL,
				$cpu['model_id'] ?? NULL, $cpu['stepping'] ?? NULL], function($v) {
					return $v !== NULL && $v !== "";
				})));
		}
		$this->add($rows, $g, gettext("Microcode"), $cpu['microcode'] ?? NULL);
		$this->add($rows, $g, gettext("Cores"), $this->coresText($cpu));
		if (!empty($cpu['hybrid'])) {
			$this->add($rows, $g, gettext("Core kinds"), sprintf(
				gettext("%d performance threads, %d efficiency threads"),
				count($cpu['hybrid']['performance'] ?? []),
				count($cpu['hybrid']['efficiency'] ?? [])));
		}
		if (count($cpu['core_types'] ?? []) > 0 && ($cpu['arch'] ?? "") !== "x86_64") {
			$this->add($rows, $g, gettext("Core types"), implode(" + ",
				array_map(function($t) {
					return sprintf("%d x %s", count($t['cpus']), $t['name']);
				}, $cpu['core_types'])));
		}
		$g = gettext("Clock speed");
		$policies = $cpu['policies'] ?? [];
		foreach ($policies as $n => $p) {
			$label = count($policies) > 1 && count(array_unique(array_map(
				function($p) { return $p['max_khz']; }, $policies))) > 1 ?
				sprintf(gettext("CPUs %s: "), $this->cpuRange($p['cpus'])) : "";
			if ($label === "" && $n > 0) {
				break;
			}
			$this->add($rows, $g, $label . gettext("Range"), sprintf(
				gettext("%s to %s"), $this->khz($p['min_khz']), $this->khz($p['max_khz'])));
			if (!empty($p['base_khz'])) {
				$this->add($rows, $g, $label . gettext("Base"), $this->khz($p['base_khz']));
			}
		}
		if (!empty($cpu['dmi_cur_mhz'])) {
			$this->add($rows, $g, gettext("Base (firmware)"), $this->khz($cpu['dmi_cur_mhz'] * 1000));
		}
		if (!empty($cpu['dmi_max_mhz'])) {
			$this->add($rows, $g, gettext("Maximum (firmware)"), $this->khz($cpu['dmi_max_mhz'] * 1000));
		}
		if (isset($cpu['boost'])) {
			$this->add($rows, $g, gettext("Boost"), $cpu['boost'] ?
				gettext("On") : gettext("Off"));
		}
		if (!empty($cpu['ext_clock_mhz'])) {
			$this->add($rows, $g, gettext("External clock"), sprintf(gettext("%d MHz"),
				$cpu['ext_clock_mhz']));
		}
		if (!empty($policies[0]['driver'])) {
			$p = $policies[0];
			$this->add($rows, $g, gettext("Frequency driver"), implode(", ",
				array_filter([$p['driver'], !empty($cpu['pstate']) ?
				sprintf(gettext("mode %s"), $cpu['pstate']) : NULL,
				!empty($p['governor']) ? sprintf(gettext("governor %s"), $p['governor']) : NULL,
				!empty($p['epp']) ? sprintf(gettext("preference %s"), $p['epp']) : NULL])));
		}
		$this->add($rows, $g, gettext("Idle driver"), $cpu['idle_driver'] ?? NULL);
		$g = gettext("Cache");
		foreach ($cpu['caches'] ?? [] as $c) {
			$name = sprintf("L%d", $c['level']) . ($c['type'] === "Data" ? " " . gettext("data") :
				($c['type'] === "Instruction" ? " " . gettext("instruction") : ""));
			if (empty($c['size_kb'])) {
				continue;
			}
			$text = $this->kib($c['size_kb']);
			if (($c['instances'] ?? 1) > 1) {
				$text = sprintf(gettext("%s each, %d of them (%s in all)"), $text,
					$c['instances'], $this->kib($c['size_kb'] * $c['instances']));
			}
			if (($c['shared_by'] ?? 1) > 1) {
				$text .= sprintf(gettext(", each shared by %d CPUs"), $c['shared_by']);
			}
			$this->add($rows, $g, $name, $text);
		}
		$g = gettext("Features");
		$this->add($rows, $g, gettext("Instruction sets"), implode(", ", $cpu['features'] ?? []));
		$this->add($rows, $g, gettext("IOMMU"), !empty($cpu['iommu']) ?
			gettext("On (devices can be passed to virtual machines)") : gettext("Off or not present"));
		$g = gettext("Security");
		$clear = 0;
		foreach ($cpu['vulnerabilities'] ?? [] as $v) {
			if (($v['status'] ?? "") === "Not affected") {
				$clear++;
				continue;
			}
			$this->add($rows, $g, str_replace("_", " ", $v['name']), $v['status'] ?? "");
		}
		if ($clear > 0) {
			$this->add($rows, $g, gettext("Not affected"), sprintf(
				gettext("%d known CPU flaws"), $clear));
		}
		return $rows;
	}

	/**
	 * Processor, live: rows {reading, value} with bars.
	 */
	public function getProcessorLive($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$live = $this->live();
		$rows = [];
		$max = $this->maxKhzByCpu($inv);
		$temps = $this->coreTemps($live);
		$rows[] = $this->reading(gettext("Use, all CPUs"), $live['busy'] ?? NULL,
			isset($live['busy']) ? sprintf("%s %%", $this->num($live['busy'], 0)) : "");
		foreach ($live['cores'] ?? [] as $core) {
			$khz = $core['khz'] ?? NULL;
			$top = $max[$core['cpu']] ?? NULL;
			$parts = [];
			if ($khz) {
				$parts[] = $this->khz($khz);
			}
			if (isset($core['busy'])) {
				$parts[] = sprintf(gettext("%s %% busy"), $this->num($core['busy'], 0));
			}
			if (isset($temps[$core['core_id'] ?? -1])) {
				$parts[] = $this->celsius($temps[$core['core_id']]);
			}
			$rows[] = $this->reading(sprintf(gettext("CPU %d clock"), $core['cpu']),
				($khz && $top) ? 100 * $khz / $top : NULL, implode(", ", $parts));
		}
		$pkg = $this->packageTemp($live);
		if ($pkg !== NULL) {
			$crit = $pkg['crit'] ?? ($pkg['max'] ?? 100000);
			$rows[] = $this->reading(gettext("Processor temperature"),
				100 * $pkg['value'] / max(1, $crit), $this->celsius($pkg['value']) .
				(!empty($pkg['crit']) ? sprintf(gettext(" (limit %s)"), $this->celsius($pkg['crit'])) : ""));
		}
		foreach ($live['power'] ?? [] as $p) {
			if (!isset($p['watts'])) {
				continue;
			}
			$rows[] = $this->reading($this->raplName($p['name']), NULL,
				sprintf(gettext("%s W"), $this->num($p['watts'], 1)));
		}
		foreach ($live['idle'] ?? [] as $st) {
			$rows[] = $this->reading(sprintf(gettext("Idle state %s"), $st['state']),
				$st['share'], sprintf(gettext("%s %% of the time"), $this->num($st['share'], 1)));
		}
		$th = $live['throttle'] ?? [];
		if (!empty($th['core']) || !empty($th['package'])) {
			$rows[] = $this->reading(gettext("Slowed down for heat"), NULL, sprintf(
				gettext("%s on cores, %s on the package, since boot"),
				$this->times($th['core'] ?? 0), $this->times($th['package'] ?? 0)));
		}
		$names = ["cpu" => gettext("Tasks waiting for a CPU"),
			"memory" => gettext("Tasks waiting for memory"),
			"io" => gettext("Tasks waiting for disks and network")];
		foreach ($live['pressure'] ?? [] as $res => $value) {
			$rows[] = $this->reading($names[$res] ?? $res, $value,
				sprintf(gettext("%s %% of the last 10 seconds"), $this->num($value, 1)));
		}
		return $rows;
	}

	// ------------------------------------------------------------ memory

	public function getMemory($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$mem = $inv['memory'] ?? [];
		$rows = [];
		$g = gettext("Memory");
		$used = array_filter($mem['modules'] ?? [], function($m) {
			return !empty($m['size_mb']);
		});
		$installed = array_sum(array_column($used, 'size_mb'));
		if ($installed > 0) {
			$this->add($rows, $g, gettext("Installed"), $this->mib($installed));
		} elseif (!empty($mem['dt_bytes'])) {
			$this->add($rows, $g, gettext("Installed"), $this->boardMemory($mem['dt_bytes']));
		}
		if ($this->solderedMemory($inv)) {
			$this->add($rows, $g, gettext("Modules"), gettext("Soldered on the board. Boards like this have no SMBIOS table, so the type, speed and maker of the memory can't be read. The board's specification lists them."));
		}
		if (!empty($mem['total_kb'])) {
			$this->add($rows, $g, gettext("Usable by the system"), $this->mib($mem['total_kb'] / 1024));
		}
		$slots = 0;
		$maxMb = 0;
		$ecc = [];
		foreach ($mem['arrays'] ?? [] as $a) {
			$slots += $a['slots'] ?? 0;
			$maxMb += $a['max_mb'] ?? 0;
			if (!empty($a['ecc'])) {
				$ecc[] = $a['ecc'];
			}
		}
		$slots = max($slots, count($mem['modules'] ?? []));
		if ($slots > 0) {
			$this->add($rows, $g, gettext("Slots"), sprintf(gettext("%d of %d used"),
				count($used), $slots));
		}
		if ($maxMb > 0) {
			$this->add($rows, $g, gettext("Largest supported (firmware)"), $this->mib($maxMb));
		}
		if (!empty($ecc)) {
			$this->add($rows, $g, gettext("Error correction (ECC)"),
				in_array("None", $ecc) ? gettext("No") : implode(", ", array_unique($ecc)));
		}
		$types = array_unique(array_filter(array_column($used, 'type')));
		$speeds = array_unique(array_filter(array_column($used, 'configured_speed')));
		if (!empty($types)) {
			$this->add($rows, $g, gettext("Type"), implode(", ", $types));
		}
		if (!empty($speeds)) {
			$this->add($rows, $g, gettext("Speed now"), implode(", ", array_map(function($s) {
				return sprintf(gettext("%d MT/s"), $s);
			}, $speeds)));
		}
		if (!empty($mem['channels'])) {
			$this->add($rows, $g, gettext("Channels"), (string)$mem['channels']);
			if (count($speeds) === 1) {
				$speed = reset($speeds);
				$this->add($rows, $g, gettext("Peak bandwidth (theory)"), sprintf(
					ngettext("%s (%d channel x %d MT/s x 8 bytes)",
						"%s (%d channels x %d MT/s x 8 bytes)", (int)$mem['channels']),
					$this->mbs($mem['channels'] * $speed * 8), $mem['channels'], $speed));
			}
		}
		$this->add($rows, $g, gettext("Bandwidth in use"),
			gettext("Not measurable on this hardware without extra counters; see the Live tab for what is in memory."));
		if (!empty($mem['devfreq'])) {
			$this->add($rows, $g, gettext("Memory controller clock (max)"),
				$this->hz($mem['devfreq']['max_hz'] ?? NULL));
		}
		$g = gettext("Error counters (EDAC)");
		foreach ($mem['edac'] ?? [] as $mc) {
			$this->add($rows, $g, $mc['mc'] . (!empty($mc['name']) ? " (" . $mc['name'] . ")" : ""),
				sprintf(gettext("%d corrected, %d uncorrected since boot"), $mc['ce'] ?? 0, $mc['ue'] ?? 0));
		}
		if (empty($mem['edac'])) {
			$this->add($rows, $g, gettext("Status"), gettext("No error-counting driver is loaded (normal without ECC memory)."));
		}
		return $rows;
	}

	/**
	 * Memory modules: rows {slot, size, type, speed, rated, maker, part, details}.
	 */
	public function getMemoryModules($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		return $this->moduleRows($this->inventory(), $this->showSerials());
	}

	/**
	 * One row per memory slot, with the SPD data of the module in it where
	 * the kernel exposes the SPD chip (matched by part number).
	 */
	private function moduleRows($inv, $serials)
	{
		$mem = $inv['memory'] ?? [];
		$spds = $mem['spd'] ?? [];
		$rows = [];
		$usedSpd = [];
		foreach ($mem['modules'] ?? [] as $m) {
			if (empty($m['size_mb'])) {
				$rows[] = ["slot" => $this->slotName($m), "size" => gettext("Empty"),
					"type" => "", "speed" => "", "rated" => "", "maker" => "",
					"part" => "", "details" => ""];
				continue;
			}
			$spd = NULL;
			foreach ($spds as $i => $s) {
				$a = $m['part'] ?? "";
				$b = $s['part'] ?? "";
				if (!in_array($i, $usedSpd) && $a !== "" && $b !== "" &&
						(strpos($a, $b) === 0 || strpos($b, $a) === 0)) {
					$spd = $s;
					$usedSpd[] = $i;
					break;
				}
			}
			$rows[] = $this->moduleRow($m, $spd, $serials);
		}
		if (empty($mem['modules']) && empty($spds) && $this->solderedMemory($inv)) {
			$size = $mem['dt_bytes'] ?? (($mem['total_kb'] ?? 0) * 1024);
			$rows[] = ["slot" => gettext("Soldered on the board"),
				"size" => $size > 0 ? $this->mib($this->nominalMib($size)) : "",
				"type" => "", "speed" => "", "rated" => "", "maker" => "", "part" => "",
				"details" => gettext("This board has no SMBIOS table, so the type, speed and maker can't be read. See the board's specification.")];
		}
		foreach ($spds as $i => $s) {
			if (!in_array($i, $usedSpd) && empty($mem['modules'])) {
				$rows[] = $this->moduleRow(["size_mb" => $s['size_mb'] ?? NULL,
					"type" => $s['type'], "locator" => sprintf(gettext("SPD at %s"), $s['addr'])],
					$s, FALSE);
			}
		}
		return $rows;
	}

	private function moduleRow($m, $spd, $serials)
	{
		$rated = $spd['speed'] ?? ($m['speed'] ?? NULL);
		$details = [];
		if (!empty($m['form'])) {
			$details[] = $m['form'];
		} elseif (!empty($spd['module'])) {
			$details[] = $spd['module'];
		}
		$ranks = $m['rank'] ?? ($spd['ranks'] ?? NULL);
		if (!empty($ranks)) {
			$details[] = sprintf(ngettext("%d rank", "%d ranks", $ranks), $ranks);
		}
		if (!empty($m['voltage'])) {
			$details[] = sprintf(gettext("%s V"), $this->num($m['voltage'], 2));
		}
		if (!empty($spd['cl'])) {
			$details[] = sprintf(gettext("timings %d-%d-%d-%d at %d MT/s"), $spd['cl'],
				$spd['trcd'], $spd['trp'], $spd['tras'], $spd['speed']);
		}
		if (!empty($spd['xmp'])) {
			$details[] = gettext("XMP profile present");
		}
		if (!empty($spd['ecc']) || (($m['total_width'] ?? 0) > ($m['data_width'] ?? 0) &&
				!empty($m['data_width']))) {
			$details[] = gettext("ECC");
		}
		if (!empty($spd['date'])) {
			$details[] = sprintf(gettext("made %s"), $spd['date']);
		}
		if (!empty($spd['dram_maker'])) {
			$details[] = sprintf(gettext("chips by %s"), $spd['dram_maker']);
		}
		if ($serials && !empty($m['serial'])) {
			$details[] = sprintf(gettext("serial %s"), $m['serial']);
		}
		return [
			"slot" => $this->slotName($m),
			"size" => !empty($m['size_mb']) ? $this->mib($m['size_mb']) : "",
			"type" => $m['type'] ?? ($spd['type'] ?? ""),
			"speed" => !empty($m['configured_speed']) ?
				sprintf(gettext("%d MT/s"), $m['configured_speed']) : "",
			"rated" => !empty($rated) ? sprintf(gettext("%d MT/s"), $rated) : "",
			"maker" => $spd['maker'] ?? ($m['manufacturer'] ?? ""),
			"part" => $m['part'] ?? ($spd['part'] ?? ""),
			"details" => implode(", ", $details),
		];
	}

	/**
	 * Memory, live: rows {reading, value} with bars of the total.
	 */
	public function getMemoryLive($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$live = $this->live();
		$m = $live['meminfo'] ?? [];
		$total = (int)($m['MemTotal'] ?? 0);
		$rows = [];
		if ($total <= 0) {
			return $rows;
		}
		$arc = (int)(($live['arc']['size'] ?? 0) / 1024);
		$free = (int)($m['MemFree'] ?? 0);
		$shmem = (int)($m['Shmem'] ?? 0);
		$cache = max(0, (int)($m['Buffers'] ?? 0) + (int)($m['Cached'] ?? 0) - $shmem);
		$apps = (int)($m['AnonPages'] ?? 0);
		$other = max(0, $total - $free - $cache - $shmem - $apps - $arc);
		$bar = function($label, $kb) use (&$rows, $total) {
			$rows[] = $this->reading($label, 100 * $kb / $total, sprintf(gettext("%s (%s %%)"),
				$this->mib($kb / 1024), $this->num(100 * $kb / $total, 0)));
		};
		$bar(gettext("Programs"), $apps);
		$bar(gettext("File cache (freed when needed)"), $cache);
		if ($arc > 0) {
			$bar(gettext("ZFS cache, ARC (shrinks when needed)"), $arc);
		}
		$bar(gettext("Shared memory and RAM disks"), $shmem);
		$bar(gettext("Kernel and other"), $other);
		$bar(gettext("Free"), $free);
		$bar(gettext("Available to programs"), (int)($m['MemAvailable'] ?? 0));
		if (!empty($m['SwapTotal'])) {
			$sw = $m['SwapTotal'] - ($m['SwapFree'] ?? 0);
			$rows[] = $this->reading(gettext("Swap in use"), 100 * $sw / $m['SwapTotal'],
				sprintf(gettext("%s of %s"), $this->mib($sw / 1024), $this->mib($m['SwapTotal'] / 1024)));
		}
		foreach ($live['power'] ?? [] as $p) {
			if (($p['name'] ?? "") === "dram" && isset($p['watts'])) {
				$rows[] = $this->reading(gettext("Memory power"), NULL,
					sprintf(gettext("%s W"), $this->num($p['watts'], 2)));
			}
		}
		if (!empty($live['dmc_hz'])) {
			$rows[] = $this->reading(gettext("Memory controller clock"), NULL, $this->hz($live['dmc_hz']));
		}
		foreach ($live['sensors'] ?? [] as $s) {
			if (($s['group'] ?? "") === "memory" && $s['kind'] === "temp") {
				$rows[] = $this->reading(sprintf(in_array($s['chip'], ["jc42", "spd5118"]) ?
					gettext("Module temperature (%s)") : gettext("Memory temperature (%s)"),
					$s['device'] ?? $s['chip']),
					NULL, $this->celsius($s['value']));
			}
		}
		return $rows;
	}

	// ------------------------------------------------------------ graphics

	/**
	 * Graphics: rows {gpu, property, value}. Integrated GPUs only get the
	 * full set; a graphics card is only named here.
	 */
	public function getGraphics($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$live = [];
		$hasIgpu = FALSE;
		foreach ($inv['graphics'] ?? [] as $gpu) {
			if (!empty($gpu['integrated'])) {
				$hasIgpu = TRUE;
			}
		}
		if ($hasIgpu) {
			foreach ($this->live()['graphics'] ?? [] as $l) {
				$live[$l['card']] = $l;
			}
		}
		$rows = [];
		foreach ($inv['graphics'] ?? [] as $gpu) {
			$name = $gpu['name'] ?? $gpu['card'];
			if (empty($gpu['integrated'])) {
				$text = gettext("A graphics card. It is listed on the PCIe page only.");
				if (($gpu['driver'] ?? "") === "nvidia" || strpos(strtolower($gpu['vendor'] ?? ""), "nvidia") !== FALSE) {
					$text .= " " . (!empty($inv['plugins']['nvidia']) ?
						gettext("Its status is in System › NVIDIA GPU.") :
						gettext("The openmediavault-nvidiamanagement plugin shows its status."));
				}
				$rows[] = $this->gpuRow($name, gettext("Kind"), $text);
				continue;
			}
			if (($gpu['kind'] ?? "") === "npu") {
				$rows[] = $this->gpuRow($name, gettext("Kind"),
					gettext("Neural processing unit for AI programs, not graphics"));
				$rows[] = $this->gpuRow($name, gettext("Driver"), $gpu['driver'] ?? "");
				continue;
			}
			if (!empty($gpu['display_only'])) {
				$rows[] = $this->gpuRow($name, gettext("Kind"),
					gettext("Display controller (no 3D or video engine)"));
				continue;
			}
			$soc = empty($gpu['pci']);
			$rows[] = $this->gpuRow($name, gettext("Kind"), $soc ?
				gettext("Part of the system on chip") : gettext("Integrated in the processor"));
			$rows[] = $this->gpuRow($name, gettext("Driver"), $gpu['driver'] ?? "");
			if (!empty($gpu['device'])) {
				$rows[] = $this->gpuRow($name, gettext("Device"), sprintf(
					gettext("%s (the vendor's own Mali driver)"), $gpu['device']));
			} else {
				$rows[] = $this->gpuRow($name, gettext("Render device"), !empty($gpu['render']) ?
					sprintf(gettext("/dev/dri/%s (programs such as Jellyfin or Plex can use it for video)"), $gpu['render']) :
					gettext("None"));
			}
			$codecs = $gpu['codecs'] ?? NULL;
			if ($soc && !is_array($codecs)) {
				$rows[] = $this->gpuRow($name, gettext("Video codecs"),
					gettext("Not checked. On a system on chip, video is done by a separate video engine."));
			} elseif (is_array($codecs)) {
				$rows[] = $this->gpuRow($name, gettext("Video decoding"), implode(", ", $codecs['decode'] ?? []) ?: gettext("None"));
				$rows[] = $this->gpuRow($name, gettext("Video encoding"), implode(", ", $codecs['encode'] ?? []) ?: gettext("None"));
			} else {
				$rows[] = $this->gpuRow($name, gettext("Video codecs"),
					gettext("Not checked. Install the vainfo package to list them."));
			}
			$f = $gpu['freq'] ?? [];
			$min = $f['RPn'] ?? ($f['min'] ?? NULL);
			$max = $f['RP0'] ?? ($f['max'] ?? NULL);
			if (!empty($gpu['devfreq'])) {
				$min = !empty($f['min']) ? round($f['min'] / 1e6) : NULL;
				$max = !empty($f['max']) ? round($f['max'] / 1e6) : NULL;
			}
			if ($min && $max) {
				$rows[] = $this->gpuRow($name, gettext("Clock range"),
					sprintf(gettext("%d to %d MHz"), $min, $max));
			}
			if (!empty($gpu['vram_bytes'])) {
				$rows[] = $this->gpuRow($name, gettext("Memory set aside"), $this->mib($gpu['vram_bytes'] / 1048576));
			}
			$outs = [];
			foreach ($gpu['outputs'] ?? [] as $o) {
				$outs[] = $o['name'] . " " . ($o['status'] === "connected" ?
					gettext("(connected)") : gettext("(not connected)"));
			}
			if (!empty($outs)) {
				$rows[] = $this->gpuRow($name, gettext("Display outputs"), implode(", ", $outs));
			}
			$l = $live[$gpu['card']] ?? [];
			$mhz = $l['act_mhz'] ?? NULL;
			if ($mhz !== NULL) {
				$rows[] = $this->gpuRow($name, gettext("Clock now"), $mhz > 0 ?
					sprintf(gettext("%d MHz"), $mhz) : gettext("Idle (clock stopped)"),
					$max ? 100 * $mhz / $max : NULL);
			}
			if (isset($l['busy'])) {
				$rows[] = $this->gpuRow($name, gettext("Busy"), sprintf(gettext("%s %%"),
					$this->num($l['busy'], 0)), $l['busy']);
			}
			if (isset($l['awake'])) {
				$rows[] = $this->gpuRow($name, gettext("Awake (not in RC6 sleep)"),
					sprintf(gettext("%s %% of the time. Intel graphics reports only this, not how busy it is."),
					$this->num($l['awake'], 0)), $l['awake']);
			}
			if (isset($l['asleep_since_boot'])) {
				$rows[] = $this->gpuRow($name, gettext("Asleep since boot"),
					sprintf(gettext("%s %% of %s hours"), $this->num($l['asleep_since_boot'],
					$l['asleep_since_boot'] < 0.1 ? 3 : 1), $this->num($l['uptime_h'], 0)));
			}
			foreach ($this->live()['power'] ?? [] as $p) {
				if (($p['name'] ?? "") === "uncore" && isset($p['watts'])) {
					$rows[] = $this->gpuRow($name, gettext("Power"), sprintf(gettext("%s W"), $this->num($p['watts'], 2)));
				}
			}
		}
		if (empty($rows)) {
			$rows[] = $this->gpuRow(gettext("None"), gettext("Graphics"),
				gettext("No graphics device was found."));
		}
		return $rows;
	}

	private function gpuRow($gpu, $property, $text, $level = NULL)
	{
		return ["gpu" => $gpu, "property" => $property, "value" => $this->cell($level, $text)];
	}

	// ------------------------------------------------------------ PCIe

	/**
	 * PCIe: rows {addr, device, kind, driver, link, capable, ceiling, slot, note}.
	 */
	public function getPcie($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$rows = [];
		foreach ($inv['pci'] ?? [] as $d) {
			$note = [];
			$cls = $d['class_id'] ?? "";
			$bridge = strpos($cls, "06") === 0;
			if (!$bridge && !empty($d['cur_width']) && !empty($d['link_cap_width']) &&
					$d['cur_width'] < $d['link_cap_width']) {
				$note[] = sprintf(gettext("Uses %d of %d lanes"), $d['cur_width'], $d['link_cap_width']);
			}
			if (!$bridge && !empty($d['board_lanes']) && !empty($d['max_width']) &&
					$d['board_lanes'] < $d['max_width']) {
				$note[] = sprintf(ngettext("The board wires %d lane to this slot",
					"The board wires %d lanes to this slot", (int)$d['board_lanes']), $d['board_lanes']);
			}
			if (!$bridge && !empty($d['max_speed']) && !empty($d['link_cap_speed']) &&
					$d['link_cap_speed'] < $d['max_speed']) {
				$note[] = sprintf(gettext("Limited to PCIe %s by the slot or bridge above"),
					$this->gen($d['link_cap_speed']));
			} elseif (!$bridge && !empty($d['cur_speed']) && !empty($d['link_cap_speed']) &&
					$d['cur_speed'] < $d['link_cap_speed']) {
				$note[] = strpos($cls, "03") === 0 ? gettext("Slows its link when idle (normal)") :
					gettext("Link slower than both ends support");
			}
			$rows[] = [
				"addr" => $this->shortAddr($d['addr']),
				"device" => $this->pciName($d),
				"kind" => $d['class'] ?? $cls,
				"driver" => $d['driver'] ?? "",
				"link" => $this->pcieLink($d['cur_speed'] ?? NULL, $d['cur_width'] ?? NULL),
				"capable" => $this->pcieLink($d['max_speed'] ?? NULL, $d['max_width'] ?? NULL),
				"ceiling" => !empty($d['path_bandwidth']) ? $this->mbs($d['path_bandwidth']) : "",
				"slot" => $d['slot'] ?? "",
				"note" => implode("; ", $note),
			];
		}
		return $rows;
	}

	// ------------------------------------------------------------ storage

	public function getStorageControllers($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$pci = $this->pciIndex($inv);
		$usb = $this->usbIndex($inv);
		$kinds = ["sata" => gettext("SATA (AHCI)"), "nvme" => gettext("NVMe"),
			"sas" => gettext("SAS"), "raid" => gettext("RAID"), "ide" => gettext("IDE"),
			"scsi" => gettext("SCSI or virtual"), "sd" => gettext("SD and eMMC"),
			"usb" => gettext("USB storage bridge"), "other" => gettext("Other")];
		$rows = [];
		foreach ($inv['storage']['controllers'] ?? [] as $c) {
			$row = ["controller" => $this->controllerName($inv, $c),
				"kind" => $kinds[$c['kind']] ?? $c['kind'], "driver" => "", "link" => "",
				"ports" => "", "ceiling" => ""];
			if (!empty($c['pci']) && isset($pci[$c['pci']])) {
				$d = $pci[$c['pci']];
				$row['driver'] = $d['driver'] ?? "";
				if ($c['kind'] === "ide" && $row['driver'] === "ahci") {
					// Some SATA cards report the IDE class but run as AHCI.
					$row['kind'] = $kinds['sata'];
				}
				$row['link'] = $this->pcieLink($d['cur_speed'] ?? NULL, $d['cur_width'] ?? NULL);
				$row['ceiling'] = !empty($d['path_bandwidth']) ? $this->mbs($d['path_bandwidth']) : "";
			} elseif (!empty($c['usb']) && isset($usb[$c['usb']])) {
				$u = $usb[$c['usb']];
				$drivers = array_filter(array_column($u['interfaces'] ?? [], 'driver'));
				$row['driver'] = implode(", ", array_unique($drivers));
				$row['link'] = $this->usbSpeed($u['speed_mbps'] ?? NULL);
			}
			if (!empty($c['ports'])) {
				$row['ports'] = (string)$c['ports'];
			}
			$rows[] = $row;
		}
		return $rows;
	}

	/**
	 * Disks and how they are connected, with live throughput against the
	 * link: rows {disk, model, connection, link, ceiling, traffic}.
	 */
	public function getStorageDevices($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$pci = $this->pciIndex($inv);
		$live = [];
		foreach ($this->live()['disks'] ?? [] as $l) {
			$live[$l['name']] = $l;
		}
		$nvme = [];
		foreach ($inv['storage']['nvme'] ?? [] as $n) {
			$nvme[$n['name']] = $n;
		}
		$rows = [];
		foreach ($inv['storage']['disks'] ?? [] as $disk) {
			$ctrl = !empty($disk['controller']) && isset($pci[$disk['controller']]) ?
				$pci[$disk['controller']] : NULL;
			$linkMbs = NULL;
			$link = "";
			$where = "";
			$model = $disk['model'] ?? "";
			switch ($disk['kind']) {
			case "sata":
				$where = sprintf(gettext("SATA port %d"), $disk['port_index'] ?? $disk['ata_port']) .
					($ctrl ? " " . sprintf(gettext("on %s"), $this->pciName($ctrl)) : "");
				$sp = $disk['link']['speed'] ?? NULL;
				if ($sp && preg_match('/^([\d.]+) Gbps/', $sp, $m)) {
					$linkMbs = (float)$m[1] * 100;
					// The kernel says "6.0 Gbps"; the other rows say "Gb/s".
					$link = sprintf(gettext("%s Gb/s"), $m[1]) . (!empty($disk['link']['limit']) &&
						preg_match('/^([\d.]+) Gbps/', $disk['link']['limit'], $lm) ?
						sprintf(gettext(" (port maximum %s)"), sprintf(gettext("%s Gb/s"), $lm[1])) : "");
				}
				break;
			case "nvme":
				$n = $nvme[$disk['nvme'] ?? ""] ?? [];
				$d = !empty($n['pci']) ? ($pci[$n['pci']] ?? NULL) : NULL;
				$model = $n['model'] ?? $model;
				$where = gettext("NVMe on PCIe") . (!empty($n['firmware']) ?
					", " . sprintf(gettext("firmware %s"), $n['firmware']) : "");
				if ($d) {
					$link = $this->pcieLink($d['cur_speed'] ?? NULL, $d['cur_width'] ?? NULL);
					if (($d['max_speed'] ?? 0) > ($d['cur_speed'] ?? 0) ||
							($d['max_width'] ?? 0) > ($d['cur_width'] ?? 0)) {
						$link .= sprintf(gettext(" (drive can do %s)"),
							$this->pcieLink($d['max_speed'] ?? NULL, $d['max_width'] ?? NULL));
					}
					$linkMbs = $d['path_bandwidth'] ?? NULL;
				}
				break;
			case "usb":
				$where = gettext("USB") . (!empty($disk['usb_bridge']) ? ", " .
					sprintf(gettext("bridge %s"), $disk['usb_bridge']) : "") .
					(!empty($disk['usb_driver']) ? ", " . ($disk['usb_driver'] === "uas" ?
					gettext("fast mode (UAS)") : gettext("basic mode (usb-storage)")) : "");
				$link = $this->usbSpeed($disk['usb_speed'] ?? NULL);
				$linkMbs = $this->usbMbs($disk['usb_speed'] ?? NULL);
				break;
			case "mmc":
				$mmc = $disk['mmc'] ?? [];
				$model = $mmc['name'] ?? $model;
				$where = trim(($mmc['type'] ?? "") . " " . gettext("card or chip") .
					(!empty($mmc['date']) ? ", " . sprintf(gettext("made %s"), $mmc['date']) : ""));
				break;
			case "virtio":
				$where = gettext("Virtual disk");
				break;
			default:
				$where = $ctrl ? $this->pciName($ctrl) : "";
			}
			$ceiling = "";
			if (in_array($disk['kind'], ["nvme", "usb"])) {
				$ceiling = $linkMbs ? $this->mbs($linkMbs) : "";
			} elseif ($ctrl && !empty($ctrl['path_bandwidth'])) {
				// The controller's PCIe link is shared by the disks on it.
				$shared = 0;
				foreach ($inv['storage']['disks'] ?? [] as $other) {
					if (($other['controller'] ?? "") === $ctrl['addr'] &&
							!in_array($other['kind'], ["nvme", "usb"])) {
						$shared++;
					}
				}
				$ceiling = $shared > 1 ? sprintf(gettext("%s shared by %d disks"),
					$this->mbs($ctrl['path_bandwidth']), $shared) : $this->mbs($ctrl['path_bandwidth']);
			}
			$l = $live[$disk['name']] ?? NULL;
			$level = NULL;
			$text = "";
			if ($l) {
				$bytes = ($l['read_bps'] ?? 0) + ($l['write_bps'] ?? 0);
				$text = sprintf(gettext("read %s, write %s"),
					$this->bytesPerSec($l['read_bps'] ?? 0), $this->bytesPerSec($l['write_bps'] ?? 0));
				$level = $linkMbs ? 100 * $bytes / ($linkMbs * 1e6) : NULL;
			}
			$rows[] = ["disk" => $disk['name'], "model" => $model,
				"size" => !empty($disk['size_bytes']) ? $this->bytes($disk['size_bytes']) : "",
				"connection" => $where, "link" => $link, "ceiling" => $ceiling,
				"traffic" => $this->cell($level, $text)];
		}
		return $rows;
	}

	// ------------------------------------------------------------ network

	/**
	 * Network adapters: rows {ifname, adapter, driver, link, fastest, pcie,
	 * details, traffic}.
	 */
	public function getNetwork($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$pci = $this->pciIndex($inv);
		$usb = $this->usbIndex($inv);
		$live = [];
		foreach ($this->live()['network'] ?? [] as $l) {
			$live[$l['ifname']] = $l;
		}
		$serials = $this->showSerials();
		$rows = [];
		foreach ($inv['network'] ?? [] as $nic) {
			$d = !empty($nic['pci']) ? ($pci[$nic['pci']] ?? NULL) : NULL;
			$l = $live[$nic['ifname']] ?? [];
			$speed = $l['speed_mbps'] ?? ($nic['speed_mbps'] ?? NULL);
			$state = $l['operstate'] ?? ($nic['operstate'] ?? "");
			$adapter = $d ? $this->pciName($d) : (!empty($nic['usb']) && isset($usb[$nic['usb']]) ?
				$this->usbName($usb[$nic['usb']]) : $this->socNicName($inv, $nic));
			$pcie = "";
			if ($d) {
				$pcie = $this->pcieLink($d['cur_speed'] ?? NULL, $d['cur_width'] ?? NULL);
				if (!empty($d['path_bandwidth'])) {
					$pcie .= ", " . sprintf(gettext("up to %s"), $this->mbps($d['path_bandwidth'] * 8)) .
						(($nic['ports_on_card'] ?? 1) > 1 ? " " . sprintf(gettext("for %d ports"),
						$nic['ports_on_card']) : "");
				}
			} elseif (!empty($nic['usb']) && isset($usb[$nic['usb']])) {
				$pcie = gettext("USB") . " " . $this->usbSpeed($usb[$nic['usb']]['speed_mbps'] ?? NULL);
			}
			$details = [];
			if (($nic['kind'] ?? "") === "wifi") {
				$details[] = gettext("Wi-Fi");
			}
			if (!empty($nic['firmware'])) {
				$details[] = sprintf(gettext("firmware %s"), $nic['firmware']);
			}
			if (!empty($nic['mtu'])) {
				$details[] = sprintf(gettext("MTU %d"), $nic['mtu']);
			}
			if (!empty($nic['wol_supported'])) {
				$details[] = strpos($nic['wol'] ?? "d", "g") !== FALSE ?
					gettext("Wake-on-LAN on") : (strpos($nic['wol_supported'], "g") !== FALSE ?
					gettext("Wake-on-LAN possible, off") : gettext("no Wake-on-LAN"));
			}
			if ($serials && !empty($nic['mac'])) {
				$details[] = sprintf(gettext("MAC %s"), $nic['mac']);
			}
			$level = NULL;
			$text = "";
			if (isset($l['rx_bps'])) {
				$text = sprintf(gettext("in %s, out %s"), $this->bps($l['rx_bps']), $this->bps($l['tx_bps']));
				$level = $speed ? 100 * max($l['rx_bps'], $l['tx_bps']) / ($speed * 1e6) : NULL;
			}
			$link = $state === "up" ? ($speed ? $this->mbps($speed) .
				(!empty($nic['duplex']) && $nic['duplex'] !== "full" ? " " . $nic['duplex'] : "") :
				gettext("Up")) : gettext("No link");
			if (!empty($nic['max_mbps']) && (int)$speed !== (int)$nic['max_mbps']) {
				$link .= " " . sprintf(gettext("(up to %s)"), $this->mbps($nic['max_mbps']));
			}
			$rows[] = [
				"ifname" => $nic['ifname'], "adapter" => $adapter,
				"driver" => $nic['driver'] ?? "",
				"link" => $link,
				"pcie" => $pcie,
				"details" => implode(", ", $details),
				"traffic" => $this->cell($level, $text),
			];
		}
		return $rows;
	}

	// ------------------------------------------------------------ USB

	/**
	 * USB: rows {port, device, kind, speed, driver, power}, in port order.
	 */
	public function getUsb($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$pci = $this->pciIndex($inv);
		$devices = $inv['usb'] ?? [];
		usort($devices, function($a, $b) {
			return [$a['bus'] ?? 0, $a['root'] ? 0 : 1, $a['name']] <=>
				[$b['bus'] ?? 0, $b['root'] ? 0 : 1, $b['name']];
		});
		$classes = ["01" => gettext("Audio"), "02" => gettext("Communication"),
			"03" => gettext("Keyboard, mouse, UPS or other HID device"), "06" => gettext("Camera"),
			"07" => gettext("Printer"), "08" => gettext("Storage"), "09" => gettext("Hub"),
			"0a" => gettext("Communication"), "0b" => gettext("Smart card"),
			"0e" => gettext("Video"), "e0" => gettext("Wireless (for example Bluetooth)"),
			"ef" => gettext("Miscellaneous"), "fe" => gettext("Application"),
			"ff" => gettext("Vendor specific")];
		$rows = [];
		foreach ($devices as $u) {
			$drivers = array_unique(array_filter(array_column($u['interfaces'] ?? [], 'driver')));
			if ($u['root']) {
				$ctrl = !empty($u['controller']) && isset($pci[$u['controller']]) ?
					$this->pciName($pci[$u['controller']]) : gettext("USB controller");
				$rows[] = ["port" => sprintf(gettext("Bus %d"), $u['bus'] ?? 0),
					"device" => sprintf(ngettext("%s, USB %s root hub, %d port",
						"%s, USB %s root hub, %d ports", $u['ports'] ?? 0), $ctrl,
						$this->usbVersion($u['version'] ?? ""), $u['ports'] ?? 0),
					"kind" => gettext("Controller"),
					"speed" => $this->usbSpeed($u['speed_mbps'] ?? NULL),
					"driver" => implode(", ", $drivers), "power" => ""];
				continue;
			}
			$cls = $u['class'] ?? "00";
			if ($cls === "00" || $cls === "ef") {
				$ic = array_unique(array_filter(array_column($u['interfaces'] ?? [], 'class')));
				$cls = count($ic) === 1 ? reset($ic) : ($ic[0] ?? $cls);
			}
			$rows[] = ["port" => $u['name'], "device" => $this->usbName($u),
				"kind" => $classes[$cls] ?? "",
				"speed" => $this->usbSpeed($u['speed_mbps'] ?? NULL),
				"driver" => implode(", ", $drivers),
				"power" => $u['max_power'] ?? ""];
		}
		foreach ($inv['thunderbolt'] ?? [] as $t) {
			$rows[] = ["port" => $t['name'], "device" => trim(($t['vendor'] ?? "") . " " .
				($t['device'] ?? "")), "kind" => gettext("Thunderbolt or USB4"),
				"speed" => "", "driver" => "thunderbolt",
				"power" => ($t['authorized'] ?? 0) ? gettext("authorized") : gettext("not authorized")];
		}
		return $rows;
	}

	// ------------------------------------------------------------ sensors

	/**
	 * Sensors: rows {part, sensor, value, limits}.
	 */
	public function getSensors($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$live = $this->live();
		$groups = ["cpu" => gettext("Processor"), "nvme" => gettext("NVMe drive"),
			"acpi" => gettext("Mainboard (ACPI)"), "gpu" => gettext("Integrated graphics"),
			"memory" => gettext("Memory"), "board" => gettext("Mainboard"),
			"chipset" => gettext("Chipset"), "power" => gettext("Power supply"),
			"fan" => gettext("Fan"), "qnap" => gettext("QNAP"), "other" => gettext("Other")];
		$kinds = ["temp" => gettext("Temperature"), "fan" => gettext("Fan"),
			"in" => gettext("Voltage"), "power" => gettext("Power"), "curr" => gettext("Current"),
			"energy" => gettext("Energy"), "humidity" => gettext("Humidity"), "pwm" => gettext("Fan duty")];
		$rows = [];
		foreach ($live['sensors'] ?? [] as $s) {
			$part = ($groups[$s['group']] ?? $s['group']) . " (" .
				($s['group'] === "nvme" && !empty($s['device']) ? $s['device'] : $s['chip']) .
				(!empty($s['owner']) ? ", " . $s['owner'] : "") . ")";
			$label = !empty($s['label']) ? $s['label'] : sprintf("%s %d",
				$kinds[$s['kind']] ?? $s['kind'], $s['index']);
			list($level, $text, $limits) = $this->sensorValue($s);
			if (!empty($s['alarm'])) {
				$text .= " " . gettext("(alarm)");
			}
			$rows[] = ["part" => $part, "sensor" => $label,
				"value" => $this->cell($level, $text), "limits" => $limits];
		}
		$chips = $inv['hwmon_chips'] ?? [];
		if (in_array("drivetemp", $chips)) {
			$rows[] = ["part" => gettext("Disks"), "sensor" => gettext("Temperature"),
				"value" => $this->cell(NULL, gettext("Not read here, because reading it can wake sleeping disks. See Storage › S.M.A.R.T.")),
				"limits" => ""];
		}
		if (!empty($inv['plugins']['qnap']) && (in_array("qnap8528", $chips) || in_array("qm2", $chips))) {
			$rows[] = ["part" => gettext("QNAP"), "sensor" => gettext("Fans and case temperatures"),
				"value" => $this->cell(NULL, gettext("Shown in System › QNAP.")), "limits" => ""];
		}
		$hasBoard = FALSE;
		foreach ($live['sensors'] ?? [] as $s) {
			if (in_array($s['group'], ["board", "fan", "qnap"]) || $s['kind'] === "fan") {
				$hasBoard = TRUE;
			}
		}
		$vendor = strtolower($inv['system']['board_vendor'] ?? "");
		if (!$hasBoard && empty($inv['system']['virt']) && preg_match(
				'/asus|gigabyte|micro-star|msi|asrock|supermicro|biostar|evga/', $vendor)) {
			$rows[] = ["part" => gettext("Mainboard"), "sensor" => gettext("Fans and voltages"),
				"value" => $this->cell(NULL, gettext("Not shown. This board probably has a sensor chip whose driver (for example nct6775 or it87) is in the Debian kernel but is not loaded. This plugin does not load drivers.")),
				"limits" => ""];
		}
		if (empty($rows)) {
			$rows[] = ["part" => gettext("None"), "sensor" => "",
				"value" => $this->cell(NULL, !empty($inv['system']['virt']) ?
					gettext("A virtual machine has no sensors.") : gettext("No sensors were found.")),
				"limits" => ""];
		}
		return $rows;
	}

	private function sensorValue($s)
	{
		$v = $s['value'];
		$limits = [];
		switch ($s['kind']) {
		case "temp":
			foreach (["max" => gettext("high"), "crit" => gettext("critical")] as $k => $name) {
				if (!empty($s[$k]) && $s[$k] < 200000 && $s[$k] > 0) {
					$limits[] = $name . " " . $this->celsius($s[$k]);
				}
			}
			$top = !empty($s['crit']) && $s['crit'] < 200000 ? $s['crit'] :
				(!empty($s['max']) && $s['max'] < 200000 ? $s['max'] : 100000);
			return [100 * $v / max(1, $top), $this->celsius($v), implode(", ", $limits)];
		case "fan":
			if (!empty($s['min'])) {
				$limits[] = sprintf(gettext("low %d RPM"), $s['min']);
			}
			return [NULL, sprintf(gettext("%d RPM"), $v), implode(", ", $limits)];
		case "pwm":
			return [100 * $v / 255, sprintf(gettext("%d %%"), round(100 * $v / 255)), ""];
		case "in":
			foreach (["min" => gettext("low"), "max" => gettext("high")] as $k => $name) {
				if (!empty($s[$k])) {
					$limits[] = $name . " " . sprintf(gettext("%s V"), $this->num($s[$k] / 1000, 2));
				}
			}
			return [NULL, sprintf(gettext("%s V"), $this->num($v / 1000, 3)), implode(", ", $limits)];
		case "power":
			return [NULL, sprintf(gettext("%s W"), $this->num($v / 1e6, 2)), ""];
		case "curr":
			return [NULL, sprintf(gettext("%s A"), $this->num($v / 1000, 2)), ""];
		case "energy":
			return [NULL, sprintf(gettext("%s J"), $this->num($v / 1e6, 1)), ""];
		case "humidity":
			return [$v / 1000, sprintf(gettext("%s %%"), $this->num($v / 1000, 0)), ""];
		}
		return [NULL, (string)$v, ""];
	}

	// ------------------------------------------------------------ system

	public function getSystem($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$s = $inv['system'] ?? [];
		$serials = $this->showSerials();
		$rows = [];
		$g = gettext("System");
		$this->add($rows, $g, gettext("Maker"), $s['vendor'] ?? NULL);
		$this->add($rows, $g, gettext("Model"), $s['product'] ?? NULL);
		$this->add($rows, $g, gettext("Version"), $s['version'] ?? NULL);
		$this->add($rows, $g, gettext("Family"), $s['family'] ?? NULL);
		$this->add($rows, $g, gettext("SKU"), $s['sku'] ?? NULL);
		if ($serials) {
			$this->add($rows, $g, gettext("Serial number"), $s['serial'] ?? NULL);
			$this->add($rows, $g, gettext("UUID"), $s['uuid'] ?? NULL);
		}
		$this->add($rows, $g, gettext("Chassis"), $s['chassis_type'] ?? NULL);
		// No maker twice: "GMKtec" and "GMKtec" give "GMKtec".
		$board = array_unique(array_filter([$s['board_vendor'] ?? NULL,
			$s['board_name'] ?? NULL, $s['board_version'] ?? NULL], function($v) {
				return $v !== NULL && $v !== "";
			}));
		$this->add($rows, $g, gettext("Board"), implode(" ", $board) ?: NULL);
		if ($serials) {
			$this->add($rows, $g, gettext("Board serial number"), $s['board_serial'] ?? NULL);
		}
		if (!empty($s['dt_model'])) {
			$this->add($rows, $g, gettext("Board (device tree)"), $s['dt_model']);
		}
		if (!empty($s['dt_compatible'])) {
			$this->add($rows, $g, gettext("Compatible with"), implode(", ", $s['dt_compatible']));
		}
		$this->add($rows, $g, gettext("System on chip"), $s['soc'] ?? NULL);
		$this->add($rows, $g, gettext("Virtualization"), !empty($s['virt']) ?
			sprintf(gettext("Virtual machine (%s)"), $s['virt']) : gettext("Real hardware"));
		$g = gettext("Firmware");
		$this->add($rows, $g, gettext("Vendor"), $s['bios_vendor'] ?? NULL);
		$this->add($rows, $g, gettext("Version"), $s['bios_version'] ?? NULL);
		$this->add($rows, $g, gettext("Date"), $s['bios_date'] ?? NULL);
		$this->add($rows, $g, gettext("Revision"), $s['bios_revision'] ?? NULL);
		$this->add($rows, $g, gettext("Embedded controller"), $s['firmware_revision'] ?? NULL);
		$this->add($rows, $g, gettext("SMBIOS version"), $s['smbios'] ?? NULL);
		$this->add($rows, $g, gettext("Boot mode"), $this->bootText($s, FALSE));
		$this->add($rows, $g, gettext("Boot loader"), !empty($s['uboot']) ? "U-Boot " . $s['uboot'] : NULL);
		if (!empty($s['uefi'])) {
			$this->add($rows, $g, gettext("Secure Boot"), ($s['secure_boot'] ?? NULL) === NULL ?
				gettext("Unknown") : ($s['secure_boot'] ? gettext("On") : gettext("Off")));
		}
		$g = gettext("Security and management");
		$tpm = array_map(function($t) {
			return !empty($t['version']) ? sprintf(gettext("TPM %d.x"), $t['version']) : $t['name'];
		}, $s['tpm'] ?? []);
		$this->add($rows, $g, gettext("TPM"), empty($tpm) ? gettext("None found") : implode(", ", $tpm));
		$psp = FALSE;
		foreach ($inv['pci'] ?? [] as $d) {
			if (($d['class_id'] ?? "") === "1080" && ($d['vendor_id'] ?? "") === "1022") {
				$psp = TRUE;
			}
		}
		if (!empty($s['mei'])) {
			$this->add($rows, $g, gettext("Intel Management Engine"), gettext("Present"));
		}
		if ($psp) {
			$this->add($rows, $g, gettext("AMD Platform Security Processor"), gettext("Present"));
		}
		$this->add($rows, $g, gettext("IPMI (remote management)"), !empty($s['ipmi']) ?
			gettext("Present") : gettext("None found"));
		$this->add($rows, $g, gettext("Hardware random numbers"), $s['rng'] ?? NULL);
		$this->add($rows, $g, gettext("Watchdog"), !empty($s['watchdog']) ?
			implode(", ", array_filter($s['watchdog'])) : gettext("None found"));
		$this->add($rows, $g, gettext("Real-time clock"), implode(", ", array_filter($s['rtc'] ?? [])) ?: NULL);
		$g = gettext("Software");
		$this->add($rows, $g, gettext("Kernel"), $s['kernel'] ?? NULL);
		$this->add($rows, $g, gettext("Debian"), $s['debian'] ?? NULL);
		return $rows;
	}

	/**
	 * Devices no other page shows: rows {device, kind, driver, where}.
	 */
	public function getOtherDevices($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$rows = [];
		foreach ($inv['pci'] ?? [] as $d) {
			$cls = $d['class_id'] ?? "";
			if (preg_match('/^(01|02|03|06)/', $cls) || $cls === "0c03" || $cls === "0805") {
				continue;
			}
			$rows[] = ["device" => $this->pciName($d), "kind" => $d['class'] ?? $cls,
				"driver" => $d['driver'] ?? "", "where" => sprintf(gettext("PCIe %s"), $this->shortAddr($d['addr']))];
		}
		$s = $inv['system'] ?? [];
		foreach ($s['bluetooth'] ?? [] as $b) {
			$rows[] = ["device" => $b, "kind" => gettext("Bluetooth"), "driver" => "", "where" => ""];
		}
		foreach ($s['serial_ports'] ?? [] as $t) {
			$rows[] = ["device" => $t, "kind" => gettext("Serial port"), "driver" => "", "where" => ""];
		}
		foreach ($s['sound'] ?? [] as $snd) {
			$rows[] = ["device" => $snd['name'], "kind" => gettext("Sound card"),
				"driver" => $snd['driver'], "where" => sprintf(gettext("card %d"), $snd['index'])];
		}
		foreach ($inv['storage']['mmc_hosts'] ?? [] as $h) {
			if (empty($h['pci'])) {
				$rows[] = ["device" => $h['platform'] ?? $h['name'], "kind" => gettext("SD and eMMC host"),
					"driver" => "", "where" => $h['name']];
			}
		}
		return $rows;
	}

	// ------------------------------------------------------------ dashboard

	public function getSummary($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$rows = [];
		foreach ($this->getOverview([], $context) as $row) {
			if (in_array($row['property'], [gettext("Model"), gettext("Processor"),
					gettext("Memory"), gettext("Integrated graphics")])) {
				$rows[] = ["property" => $row['property'], "value" => $row['value']['value'] ?? ""];
			}
		}
		return $rows;
	}

	/**
	 * Dashboard: one bar per CPU, {label, level, text}.
	 */
	public function getCoreBars($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$inv = $this->inventory();
		$max = $this->maxKhzByCpu($inv);
		$rows = [];
		foreach ($this->live()['cores'] ?? [] as $core) {
			$khz = $core['khz'] ?? NULL;
			$top = $max[$core['cpu']] ?? NULL;
			$rows[] = ["label" => sprintf(gettext("CPU %d"), $core['cpu']),
				"level" => ($khz && $top) ? round(min(100, 100 * $khz / $top), 1) : 0,
				"text" => ($khz ? $this->khz($khz) : gettext("no reading")) .
					(isset($core['busy']) ? ", " . sprintf(gettext("%s %% busy"), $this->num($core['busy'], 0)) : "")];
		}
		return $rows;
	}

	/**
	 * Dashboard gauges: {cpu_temp, cpu_power, gpu_busy}, null when none.
	 */
	public function getGauges($params, $context)
	{
		$this->validateMethodContext($context, ["role" => OMV_ROLE_ADMINISTRATOR]);
		$live = $this->live();
		$pkg = $this->packageTemp($live);
		$power = NULL;
		foreach ($live['power'] ?? [] as $p) {
			if (strpos($p['name'] ?? "", "package") === 0 && isset($p['watts'])) {
				$power = ($power ?? 0) + $p['watts'];
			}
		}
		$gpu = NULL;
		foreach ($live['graphics'] ?? [] as $g) {
			// Busy where the driver counts it, else the awake share (Intel).
			if (isset($g['busy']) || isset($g['awake'])) {
				$gpu = $g['busy'] ?? $g['awake'];
				break;
			}
		}
		return ["cpu_temp" => $pkg !== NULL ? round($pkg['value'] / 1000, 1) : NULL,
			"cpu_power" => $power !== NULL ? round($power, 1) : NULL,
			"gpu_busy" => $gpu];
	}

	// ------------------------------------------------------------ helper

	/**
	 * Run the helper with an argv array (proc_open with an array runs no
	 * shell) and return its decoded JSON.
	 */
	private function helper(array $parts, $refresh = FALSE)
	{
		$key = implode(",", $parts) . ($refresh ? "!" : "");
		if (isset($this->cache[$key])) {
			return $this->cache[$key];
		}
		$argv = array_merge([self::HELPER, "get"], $parts);
		if ($refresh) {
			$argv[] = "--refresh";
		}
		[$status, $out] = $this->runHelper($argv);
		$data = json_decode($out, TRUE);
		if ($status !== 0 || !is_array($data) || ($data['version'] ?? 0) !== 1) {
			throw new \OMV\Exception(gettext("The hardware helper failed."));
		}
		$this->cache[$key] = $data;
		if (isset($data['inventory'])) {
			$this->cache['inventory'] = $data;
		}
		return $data;
	}

	/**
	 * [exit status, output] of the helper, with a time and size limit.
	 */
	private function runHelper(array $argv)
	{
		$spec = [0 => ["file", "/dev/null", "r"], 1 => ["pipe", "w"],
			2 => ["file", "/dev/null", "w"]];
		$proc = proc_open($argv, $spec, $pipes, "/",
			["PATH" => "/usr/sbin:/usr/bin:/sbin:/bin", "LC_ALL" => "C"]);
		if (!is_resource($proc)) {
			throw new \OMV\Exception(gettext("Could not start the hardware helper."));
		}
		stream_set_blocking($pipes[1], FALSE);
		$out = "";
		$deadline = microtime(TRUE) + self::HELPER_TIMEOUT;
		while (!feof($pipes[1])) {
			$read = [$pipes[1]];
			$write = $except = NULL;
			$left = $deadline - microtime(TRUE);
			if ($left <= 0 || strlen($out) > self::OUTPUT_MAX_BYTES) {
				proc_terminate($proc, 9);
				fclose($pipes[1]);
				proc_close($proc);
				throw new \OMV\Exception(gettext("The hardware helper did not finish in time."));
			}
			if (stream_select($read, $write, $except, (int)ceil($left)) > 0) {
				$chunk = fread($pipes[1], 65536);
				if ($chunk !== FALSE) {
					$out .= $chunk;
				}
			}
		}
		fclose($pipes[1]);
		return [proc_close($proc), $out];
	}

	private function inventory()
	{
		if (isset($this->cache['live'])) {
			return $this->cache['live']['inventory'];
		}
		return $this->helper(["inventory"])['inventory'] ?? [];
	}

	private function live()
	{
		if (!isset($this->cache['live'])) {
			$this->cache['live'] = $this->helper(["inventory", "live"]);
		}
		return $this->cache['live']['live'] ?? [];
	}

	private function showSerials()
	{
		if ($this->forceHideSerials) {
			return FALSE;
		}
		$db = \OMV\Config\Database::getInstance();
		return (bool)$db->get("conf.service.hardwareinfo")->get("showserials");
	}

	// ------------------------------------------------------------ wording

	private function findingText($f)
	{
		switch ($f['code'] ?? "") {
		case "virtual":
			return [sprintf(gettext("This is a virtual machine (%s)."), $f['virt']),
				gettext("Most values describe the virtual hardware, not the real one.")];
		case "pcie_width":
			return [sprintf(gettext("%s uses %d of its %d PCIe lanes."), $f['name'],
				$f['width'], $f['cap_width']),
				sprintf(gettext("Its link carries %s instead of %s. Check that the card sits fully in the slot, and whether the slot shares its lanes with another slot."),
				$this->mbs($f['bandwidth']), $this->mbs($f['cap_bandwidth']))];
		case "nic_pcie":
			return [sprintf(gettext("%s can carry less than its network speed."), $f['name']),
				sprintf(gettext("The PCIe path allows about %s, but one port can do %s (%d ports on the card)."),
				$this->mbps($f['ceiling_mbps']), $this->mbps($f['max_mbps']), $f['ports'])];
		case "nvme_shared":
			return [sprintf(gettext("%d NVMe drives share one PCIe %s x%d link."), $f['drives'],
				$this->genNumber($f['gen']), $f['width']),
				sprintf(gettext("The link carries %s; the drives together could use %s."),
				$this->mbs($f['bandwidth']), $this->mbs($f['need']))];
		case "nvme_slow_bridge":
			return [sprintf(gettext("%s runs at PCIe %s."), $f['name'], $this->genNumber($f['gen'])),
				sprintf(gettext("The drive supports PCIe %s, but the slot or bridge above it does not."),
				$this->genNumber($f['max_gen']))];
		case "memory_speed":
			return [sprintf(ngettext("%d memory module runs at %d MT/s.",
				"%d memory modules run at %d MT/s.", $f['modules']), $f['modules'], $f['speed']),
				sprintf(gettext("The modules are rated for %d MT/s. The processor or the firmware sets the lower speed; this is often normal with several modules or an older processor."),
				$f['rated'])];
		case "ecc_errors":
			return [sprintf(gettext("Memory errors were found by %s."), $f['mc']),
				sprintf(gettext("%d corrected and %d uncorrected since boot. Many corrected errors point to a failing module."),
				$f['ce'], $f['ue'])];
		case "throttle":
			return [gettext("The processor slowed down because of heat."),
				sprintf(gettext("%s on cores and %s on the package since boot. Check the cooling."),
				$this->times($f['core'] ?? 0), $this->times($f['package'] ?? 0))];
		case "undervoltage":
			return [gettext("The power supply voltage is too low."),
				gettext("The board reports under-voltage. Use a stronger power supply.")];
		case "sensor_hot":
			return [sprintf(gettext("%s is at its critical temperature."), trim($f['chip'] . " " . ($f['label'] ?? ""))),
				sprintf(gettext("%s, limit %s."), $this->celsius($f['value']), $this->celsius($f['crit']))];
		case "gpu_awake":
			return [sprintf(gettext("%s almost never sleeps."), $f['name']),
				sprintf(gettext("It was in its power-saving sleep (RC6) for %s %% of the %s hours since boot. If nothing uses it all the time, a program that keeps the graphics device open (for example a media server in a container) may hold it awake. This costs power."),
				$this->num($f['asleep'], $f['asleep'] < 0.1 ? 3 : 1), $this->num($f['uptime_h'], 0))];
		case "sata_slow":
			return [sprintf(gettext("%s links at %s."), $f['disk'], $f['speed']),
				sprintf(gettext("The port can do %s. The disk, the cable or the backplane may limit it."), $f['limit'])];
		}
		return NULL;
	}

	private function machineName($inv)
	{
		$s = $inv['system'] ?? [];
		if (!empty($s['dt_model'])) {
			return $s['dt_model'];
		}
		$name = trim(($s['vendor'] ?? "") . " " . ($s['product'] ?? ""));
		if ($name === "") {
			$name = trim(($s['board_vendor'] ?? "") . " " . ($s['board_name'] ?? ""));
		}
		if ($name === "") {
			$name = gettext("Not reported by the firmware");
		}
		return $name;
	}

	private function cpuSummary($inv)
	{
		$cpu = $inv['cpu'] ?? [];
		$model = $cpu['model'] ?? ($cpu['bios_model'] ?? gettext("Unknown"));
		$max = 0;
		foreach ($cpu['policies'] ?? [] as $p) {
			$max = max($max, $p['max_khz'] ?? 0);
		}
		$max = max($max, ($cpu['dmi_max_mhz'] ?? 0) * 1000);
		return $model . ", " . $this->coresText($cpu) . ($max > 0 ?
			", " . sprintf(gettext("up to %s"), $this->khz($max)) : "");
	}

	private function coresText($cpu)
	{
		$cores = $cpu['cores'] ?? 0;
		$threads = $cpu['threads'] ?? 0;
		$text = $threads > $cores && $cores > 0 ?
			sprintf(gettext("%d cores, %d threads"), $cores, $threads) :
			sprintf(ngettext("%d core", "%d cores", max($cores, $threads)), max($cores, $threads));
		if (($cpu['sockets'] ?? 1) > 1) {
			$text .= ", " . sprintf(gettext("%d sockets"), $cpu['sockets']);
		}
		return $text;
	}

	private function memorySummary($inv)
	{
		$mem = $inv['memory'] ?? [];
		$used = array_filter($mem['modules'] ?? [], function($m) {
			return !empty($m['size_mb']);
		});
		if (empty($used)) {
			$usable = !empty($mem['total_kb']) ? $this->mib($mem['total_kb'] / 1024) : NULL;
			if (!empty($mem['dt_bytes']) && $usable !== NULL) {
				return sprintf(gettext("%s on the board, %s usable"),
					$this->mib($this->nominalMib($mem['dt_bytes'])), $usable);
			}
			return $usable;
		}
		$types = array_unique(array_filter(array_column($used, 'type')));
		$speeds = array_unique(array_filter(array_column($used, 'configured_speed')));
		$slots = 0;
		$ecc = NULL;
		foreach ($mem['arrays'] ?? [] as $a) {
			$slots += $a['slots'] ?? 0;
			$ecc = $a['ecc'] ?? $ecc;
		}
		$slots = max($slots, count($mem['modules']));
		$text = $this->mib(array_sum(array_column($used, 'size_mb'))) . " " . implode("/", $types);
		if (count($speeds) === 1) {
			$text .= " " . sprintf(gettext("at %d MT/s"), reset($speeds));
		}
		$text .= ", " . sprintf(gettext("%d of %d slots"), count($used), $slots);
		$groups = [];
		foreach ($this->moduleRows($inv, FALSE) as $row) {
			if ($row['size'] === gettext("Empty") || $row['size'] === "") {
				continue;
			}
			// Part numbers differ in their last letters between batches.
			$part = preg_replace('/\.[A-Z0-9]+$/', '', $row['part']);
			$key = trim($row['size'] . " " . $row['maker'] . " " . $part);
			$groups[$key] = ($groups[$key] ?? 0) + 1;
		}
		$names = [];
		foreach ($groups as $key => $n) {
			$names[] = sprintf("%d x %s", $n, $key);
		}
		if (!empty($names)) {
			$text .= " (" . implode(", ", $names) . ")";
		}
		if ($ecc !== NULL) {
			$text .= ", " . ($ecc === "None" ? gettext("no ECC") : $ecc);
		}
		return $text;
	}

	private function firmwareSummary($s)
	{
		$parts = array_filter([$s['bios_vendor'] ?? NULL, $s['bios_version'] ?? NULL,
			$s['bios_date'] ?? NULL]);
		$text = implode(" ", $parts);
		$mode = !empty($s['uefi']) ? "UEFI" . (($s['secure_boot'] ?? NULL) === TRUE ?
			", " . gettext("Secure Boot on") : (($s['secure_boot'] ?? NULL) === FALSE ?
			", " . gettext("Secure Boot off") : "")) : $this->bootText($s);
		return trim($text . ($text !== "" ? ", " : "") . $mode);
	}

	/**
	 * How the machine started. Arm boards without UEFI start from a boot
	 * loader (mostly U-Boot) with a device tree: there is no BIOS.
	 */
	private function bootText($s, $withLoader = TRUE)
	{
		if (!empty($s['uefi'])) {
			return "UEFI";
		}
		$boot = $s['boot'] ?? (!empty($s['dt_model']) || !empty($s['dt_compatible']) ?
			"devicetree" : "bios");
		if ($boot === "devicetree") {
			return !empty($s['uboot']) && $withLoader ?
				sprintf(gettext("U-Boot %s, device tree"), $s['uboot']) :
				gettext("Boot loader with device tree (no BIOS or UEFI)");
		}
		return gettext("Legacy BIOS boot");
	}

	/**
	 * Memory soldered on a board without SMBIOS: nothing tells its type,
	 * speed or maker.
	 */
	private function solderedMemory($inv)
	{
		$mem = $inv['memory'] ?? [];
		$s = $inv['system'] ?? [];
		$dt = ($s['boot'] ?? "") === "devicetree" || (empty($s['uefi']) && !empty($s['dt_model']));
		return $dt && empty($mem['modules']) && empty($mem['spd']);
	}

	private function controllerName($inv, $c)
	{
		if (!empty($c['pci'])) {
			$pci = $this->pciIndex($inv);
			return isset($pci[$c['pci']]) ? $this->pciName($pci[$c['pci']]) : $c['pci'];
		}
		if (!empty($c['usb'])) {
			$usb = $this->usbIndex($inv);
			return isset($usb[$c['usb']]) ? $this->usbName($usb[$c['usb']]) : $c['usb'];
		}
		return $c['kind'] ?? "";
	}

	/**
	 * A PCI address without the domain when it is the usual 0000.
	 */
	private function shortAddr($addr)
	{
		return preg_replace('/^0000:/', '', (string)$addr);
	}

	private function pciIndex($inv)
	{
		$index = [];
		foreach ($inv['pci'] ?? [] as $d) {
			$index[$d['addr']] = $d;
		}
		return $index;
	}

	private function usbIndex($inv)
	{
		$index = [];
		foreach ($inv['usb'] ?? [] as $u) {
			$index[$u['name']] = $u;
		}
		return $index;
	}

	private function pciName($d)
	{
		$vendor = $d['vendor'] ?? "";
		$device = $d['device'] ?? "";
		// lspci names such as "Advanced Micro Devices, Inc. [AMD]".
		// "Advanced Micro Devices, Inc. [AMD/ATI]" gives "AMD".
		$vendor = preg_replace('/^.*\[(\w[\w ]*)(\/[\w ]+)?\]$/', '$1', $vendor);
		$vendor = preg_replace('/,? (Inc|Corporation|Corp|Co|Ltd|Technology|Electronics)\.?.*$/i', '', $vendor);
		// pci.ids sometimes repeats the maker: "AMD IPU Device".
		if ($vendor !== "" && stripos($device, $vendor . " ") === 0) {
			$vendor = "";
		}
		$name = trim($vendor . " " . $device);
		return $name !== "" ? $name : sprintf("%s:%s", $d['vendor_id'] ?? "?", $d['device_id'] ?? "?");
	}

	private function usbName($u)
	{
		$name = $u['lsusb'] ?? "";
		if ($name === "" || $name === NULL) {
			$name = trim(($u['manufacturer'] ?? "") . " " . ($u['product'] ?? ""));
		}
		if ($name === "") {
			$name = sprintf("%s:%s", $u['vendor_id'] ?? "?", $u['product_id'] ?? "?");
		}
		return $name;
	}

	private function slotName($m)
	{
		$slot = $m['locator'] ?? "";
		if (!empty($m['bank']) && strpos($slot, $m['bank']) === FALSE) {
			$slot = trim($m['bank'] . " " . $slot);
		}
		return $slot;
	}

	private function reading($reading, $level, $text)
	{
		return ["reading" => $reading, "value" => $this->cell($level, $text)];
	}

	private function add(&$rows, $group, $property, $value)
	{
		if ($value === NULL || $value === "") {
			return;
		}
		$rows[] = ["group" => $group, "property" => $property,
			"value" => $this->cell(NULL, (string)$value)];
	}

	/**
	 * A cell of a shapeShifter column: a bar with its text when the level
	 * is a number, plain (escaped) text otherwise.
	 */
	private function cell($level, $text)
	{
		if (is_numeric($level)) {
			return ["type" => "progressBar",
				"value" => max(0, min(100, round($level, 1))), "text" => (string)$text];
		}
		return ["type" => "text", "value" => (string)$text];
	}

	/**
	 * The top clock of each CPU, for the bars. Drivers such as
	 * acpi-cpufreq report the base clock as their maximum; with boost on,
	 * the firmware's maximum is the real top.
	 */
	private function maxKhzByCpu($inv)
	{
		$cpu = $inv['cpu'] ?? [];
		$boost = !empty($cpu['boost']) ? ($cpu['dmi_max_mhz'] ?? 0) * 1000 : 0;
		$max = [];
		foreach ($cpu['policies'] ?? [] as $p) {
			foreach ($p['cpus'] ?? [] as $c) {
				$top = max($p['max_khz'] ?? 0, $boost);
				$max[$c] = $top > 0 ? $top : NULL;
			}
		}
		return $max;
	}

	private function coreTemps($live)
	{
		$temps = [];
		foreach ($live['sensors'] ?? [] as $s) {
			if (($s['chip'] ?? "") === "coretemp" && preg_match('/^Core (\d+)$/', $s['label'] ?? "", $m)) {
				$temps[(int)$m[1]] = $s['value'];
			}
		}
		return $temps;
	}

	private function packageTemp($live)
	{
		$pick = NULL;
		$rank = 99;
		foreach ($live['sensors'] ?? [] as $s) {
			if (($s['group'] ?? "") !== "cpu" || ($s['kind'] ?? "") !== "temp") {
				continue;
			}
			$label = $s['label'] ?? "";
			$r = preg_match('/^(Package id 0|Tdie)$/', $label) ? 0 :
				(preg_match('/^Tctl$/', $label) ? 1 : ($label === "" ? 2 : 3));
			if ($r < $rank) {
				$rank = $r;
				$pick = $s;
			}
		}
		return $pick;
	}

	private function raplName($name)
	{
		$names = ["package-0" => gettext("Processor power"), "package-1" => gettext("Processor 2 power"),
			"core" => gettext("Core power"), "uncore" => gettext("Graphics power"),
			"dram" => gettext("Memory power"), "psys" => gettext("Platform power")];
		return $names[$name] ?? $name;
	}

	private function cpuRange($cpus)
	{
		if (empty($cpus)) {
			return "";
		}
		return count($cpus) > 1 ? sprintf("%d-%d", min($cpus), max($cpus)) : (string)$cpus[0];
	}

	private function gen($speed)
	{
		$gens = ["2.5" => "1.0", "5" => "2.0", "8" => "3.0", "16" => "4.0", "32" => "5.0", "64" => "6.0"];
		$key = rtrim(rtrim(sprintf("%.1f", $speed), "0"), ".");
		return $gens[$key] ?? (string)$speed;
	}

	private function genNumber($gen)
	{
		return $gen ? sprintf("%d.0", $gen) : "?";
	}

	private function pcieLink($speed, $width)
	{
		if (empty($speed) || empty($width)) {
			return "";
		}
		$lane = ["2.5" => 250, "5" => 500, "8" => 984.6, "16" => 1969.2, "32" => 3938.5, "64" => 7563];
		$key = rtrim(rtrim(sprintf("%.1f", $speed), "0"), ".");
		return sprintf(gettext("PCIe %s x%d (%s)"), $this->gen($speed), $width,
			$this->mbs(($lane[$key] ?? 0) * $width));
	}

	private function usbSpeed($mbps)
	{
		if (empty($mbps)) {
			return "";
		}
		$names = ["1.5" => "USB 1 (1.5 Mb/s)", "12" => "USB 1 (12 Mb/s)", "480" => "USB 2 (480 Mb/s)",
			"5000" => "USB 3 (5 Gb/s)", "10000" => "USB 3 (10 Gb/s)", "20000" => "USB 3 (20 Gb/s)",
			"40000" => "USB4 (40 Gb/s)"];
		$key = rtrim(rtrim(sprintf("%.1f", $mbps), "0"), ".");
		return $names[$key] ?? $this->mbps($mbps);
	}

	private function usbMbs($mbps)
	{
		$map = ["480" => 40, "5000" => 450, "10000" => 1000, "20000" => 2000, "40000" => 4000];
		$key = rtrim(rtrim(sprintf("%.1f", $mbps ?? 0), "0"), ".");
		return $map[$key] ?? NULL;
	}

	private function usbVersion($v)
	{
		return trim(preg_replace('/^0*(\d+)\.(\d)0$/', '$1.$2', trim($v)));
	}

	private function num($value, $decimals)
	{
		return number_format((float)$value, $decimals, ".", "");
	}

	private function khz($khz)
	{
		if (empty($khz)) {
			return "";
		}
		return $khz >= 1000000 ? sprintf(gettext("%s GHz"), $this->num($khz / 1e6, 2)) :
			sprintf(gettext("%d MHz"), round($khz / 1000));
	}

	private function hz($hz)
	{
		if (empty($hz)) {
			return "";
		}
		return $this->khz($hz / 1000);
	}

	private function celsius($milli)
	{
		return sprintf(gettext("%s °C"), $this->num($milli / 1000, 1));
	}

	private function kib($kb)
	{
		return $kb >= 1024 ? sprintf(gettext("%s MiB"), $this->num($kb / 1024, $kb % 1024 ? 1 : 0)) :
			sprintf(gettext("%d KiB"), $kb);
	}

	/**
	 * The memory size a board is sold with. The device tree leaves out
	 * what the SoC reserves for itself (a 4 GB board shows about 3.8 GiB),
	 * so round up to the next usual size when the gap is small.
	 */
	private function nominalMib($bytes)
	{
		$mib = $bytes / 1048576;
		foreach ([256, 512, 1024, 1536, 2048, 3072, 4096, 6144, 8192, 12288, 16384,
				24576, 32768, 49152, 65536] as $size) {
			if ($mib <= $size) {
				return $mib >= $size * 0.875 ? $size : $mib;
			}
		}
		return $mib;
	}

	private function boardMemory($bytes)
	{
		$nominal = $this->nominalMib($bytes);
		$seen = $bytes / 1048576;
		// No note when both sizes print the same (8 GiB and 7.98 GiB).
		return $this->mib($nominal) === $this->mib($seen) ? $this->mib($nominal) :
			sprintf(gettext("%s (the boot loader reports %s; the system on chip reserves the rest)"),
			$this->mib($nominal), $this->mib($seen));
	}

	/**
	 * A network adapter that is not on PCI or USB is part of the SoC.
	 */
	private function socNicName($inv, $nic)
	{
		$s = $inv['system'] ?? [];
		if (empty($s['dt_model']) && empty($s['dt_compatible'])) {
			return $nic['driver'] ?? "";
		}
		return gettext("Part of the system on chip");
	}

	private function times($n)
	{
		return sprintf(ngettext("%d time", "%d times", (int)$n), (int)$n);
	}

	private function mib($mb)
	{
		if ($mb >= 1024 * 1024) {
			return sprintf(gettext("%s TiB"), $this->num($mb / 1048576, 1));
		}
		if ($mb >= 1024) {
			$g = $mb / 1024;
			return sprintf(gettext("%s GiB"), $this->num($g, abs($g - round($g)) < 0.05 ? 0 : 1));
		}
		return sprintf(gettext("%d MiB"), round($mb));
	}

	private function bytes($b)
	{
		$units = ["B", "KB", "MB", "GB", "TB", "PB"];
		$i = 0;
		while ($b >= 1000 && $i < count($units) - 1) {
			$b /= 1000;
			$i++;
		}
		return sprintf("%s %s", $this->num($b, $i > 0 && $b < 100 ? 1 : 0), $units[$i]);
	}

	private function mbs($mbs)
	{
		return $mbs >= 1000 ? sprintf(gettext("%s GB/s"), $this->num($mbs / 1000, $mbs >= 10000 ? 0 : 1)) :
			sprintf(gettext("%d MB/s"), round($mbs));
	}

	private function bytesPerSec($bps)
	{
		return $this->bytes($bps) . "/s";
	}

	private function mbps($mbps)
	{
		return $mbps >= 1000 ? sprintf(gettext("%s Gb/s"), $this->num($mbps / 1000, fmod($mbps, 1000) ? 1 : 0)) :
			sprintf(gettext("%d Mb/s"), round($mbps));
	}

	private function bps($bps)
	{
		if ($bps >= 1e9) {
			return sprintf(gettext("%s Gb/s"), $this->num($bps / 1e9, 2));
		}
		if ($bps >= 1e6) {
			return sprintf(gettext("%s Mb/s"), $this->num($bps / 1e6, 1));
		}
		return sprintf(gettext("%s kb/s"), $this->num($bps / 1e3, 0));
	}
}
