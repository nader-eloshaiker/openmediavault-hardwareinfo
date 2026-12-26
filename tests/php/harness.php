<?php
/**
 * Calls every RPC method of OMVRpcServiceHardwareInfo with OMV's classes
 * stubbed, against the helper output in /data/current.json (the helper
 * is replaced by `cat`). Any PHP warning or notice fails the run. Prints
 * the results as JSON for the Python test to check.
 */
namespace OMV\Rpc {
	abstract class ServiceAbstract {
		public static $options = [];
		protected function registerMethod($name, $method = NULL, $options = []) {
			self::$options[$name] = $options;
		}
		protected function validateMethodContext($context, $roles) {
			if (($context['role'] ?? 0) !== OMV_ROLE_ADMINISTRATOR) {
				throw new \Exception("role not checked");
			}
		}
		protected function validateMethodParams($params, $schema) {}
	}
}
namespace OMV\Config {
	class Obj {
		private $data;
		public function __construct($d) { $this->data = $d; }
		public function get($k) { return $this->data[$k]; }
		public function getAssoc() { return $this->data; }
		public function setAssoc($d) { $this->data = array_merge($this->data, $d); }
	}
	class Database {
		public static $serials = FALSE;
		public static function getInstance() { return new Database(); }
		public function get($id) { return new Obj(["showserials" => self::$serials]); }
		public function getAssoc($id) { return ["showserials" => self::$serials]; }
		public function set($o) {}
	}
}
namespace OMV {
	class Exception extends \Exception {}
}
namespace {
	define("OMV_ROLE_ADMINISTRATOR", 1);
	if (!function_exists("gettext")) {
		function gettext($s) { return $s; }
		function ngettext($a, $b, $n) { return $n == 1 ? $a : $b; }
	}
	set_error_handler(function($no, $str, $file, $line) {
		throw new \ErrorException("$str at $file:$line", 0, $no, $file, $line);
	});
	require "/src/usr/share/openmediavault/engined/rpc/hardwareinfo.inc";
	$methods = ["getOverview", "getFindings", "getProcessor", "getProcessorLive",
		"getMemory", "getMemoryModules", "getMemoryLive", "getGraphics", "getPcie",
		"getStorageControllers", "getStorageDevices", "getNetwork", "getUsb",
		"getSensors", "getSystem", "getOtherDevices", "getSummary", "getCoreBars",
		"getGauges", "getSettings", "getReport", "getRecording"];
	$ctx = ["role" => OMV_ROLE_ADMINISTRATOR];
	$out = [];
	foreach ([FALSE, TRUE] as $serials) {
		\OMV\Config\Database::$serials = $serials;
		$svc = new OMVRpcServiceHardwareInfo();
		$svc->initialize();
		foreach ($methods as $m) {
			$out[$serials ? "serials" : "plain"][$m] = $svc->$m([], $ctx);
		}
	}
	// A call without the admin role must fail.
	try {
		(new OMVRpcServiceHardwareInfo())->getOverview([], ["role" => 0]);
		$out['role_checked'] = FALSE;
	} catch (\Exception $e) {
		$out['role_checked'] = TRUE;
	}
	$out['method_options'] = \OMV\Rpc\ServiceAbstract::$options;
	echo json_encode($out, JSON_PRETTY_PRINT | JSON_UNESCAPED_UNICODE | JSON_UNESCAPED_SLASHES);
}
