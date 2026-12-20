<?php
$sensorsStr = shell_exec('/usr/bin/sensors -j');
$sensors = $sensorsStr ? json_decode($sensorsStr, true) : [];

$uptime = 'N/A';
$load1min = 'N/A';
$uptimeOutput = shell_exec('uptime');
if ($uptimeOutput && preg_match('/^\s*(..:..:..) up (.*),  ([0-9]+ users),  load average: ([0-9.]+), ([0-9.]+), ([0-9.]+)$/', $uptimeOutput, $matches)) {
	$uptime = preg_replace('/, /', " ", $matches[2]);
	$load1min = $matches[4];
}

$displays = [
	[
		'label' => 'CPU',
		'data' => $sensors['coretemp-isa-0000']['Package id 0']['temp1_input'] ?? 'N/A',
		'labelColor' => 'blue',
		'color' => 'red',
		'background' => 'silver',
	],
	[
		'label' => 'PNY NVME',
		'data' => $sensors['nvme-pci-0200']['Composite']['temp1_input'] ?? 'N/A',
	],
	[
		'label' => 'WD Blue NVME',
		'data' => $sensors['nvme-pci-0300']['Composite']['temp1_input'] ?? 'N/A',
	],
	[
		'label' => 'Uptime',
		'data' => $uptime,
		'labelX' => 100,
		'labelY' => 100,
	],
	[
		'label' => 'Load 1 min',
		'data' => $load1min,
		'color' => 'green',
		'labelColor' => 'dArK Green',
		'fullDraw' => true,
	],
];

header('Content-Type: application/json; charset=utf-8');
print json_encode(['interval' => 5000, 'displays' => $displays]) . "\n";
