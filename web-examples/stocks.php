<?php
$rawStocks = $_GET['stocks'] ?? '';
$stocks = array_values(array_filter(array_map('trim', explode(",", $rawStocks)), 'strlen'));
if (empty($stocks)) {
	http_response_code(400);
	header('Content-Type: application/json; charset=utf-8');
	echo json_encode(['error' => 'Missing stocks query parameter']);
	exit;
}

$displays = ['interval' => 20000, 'displays' => []];
foreach ($stocks as $stock) {
	$stockData = outputStockDisplay($stock);
	$displays['displays'][] = $stockData;
}

header('Content-Type: application/json; charset=utf-8');
echo json_encode($displays);
exit;

function get_stock_data($symbol)
{
	$apiKey = getenv('MARKETDATA_API_KEY') ?: 'YOUR_API_KEY';
	$url = sprintf('https://api.marketdata.app/v1/stocks/quotes/%s/?token=%s', rawurlencode($symbol), rawurlencode($apiKey));
	$json = @file_get_contents($url);
	if ($json === false) {
		return null;
	}
	return json_decode($json, true);
}

function outputStockDisplay($symbol)
{
	$data = get_stock_data($symbol);
	$price = $data['last'][0] ?? 0.0;
	$change = $data['change'][0] ?? 0.0;
	$changePercent = $data['changepct'][0] ?? 0.0;
	$changePercent = round($changePercent * 100, 2);
	$changeColor = ($change >= 0) ? 'green' : 'red';

	$headerColor = 'blue';

	$output = [
		'fullDraw' => false,
		'data' => [
			[
				'type' => 'rectangle',
				'x' => 0,
				'y' => 0,
				'height' => 50,
				'width' => 240,
				'color' => $headerColor,
				'filled' => true,
			],
			[
				'type' => 'text',
				'x' => 120,
				'y' => 27,
				'font' => 1,
				'size' => 4,
				'text' => $symbol,
				'align' => 'center',
				'color' => 'white',
				'background' => $headerColor,
			],
            [
                'type' => 'rectangle',
                'x' => 0,
                'y' => 50,
                'width' => 240,
                'height' => 190,
                'filled' => true,
                'color' => 'black',
            ],
			[
				'type' => 'text',
				'x' => 120,
				'y' => 51 + 32,
				'font' => 1,
				'size' => 4,
				'align' => 'center',
				'text' => sprintf('$%.2f', $price),
				'color' => 'white',
				'background' => 'black',
			],
			[
				'type' => 'text',
				'x' => 120,
				'y' => 147,
				'font' => 1,
				'size' => 4,
				'align' => 'center',
				'text' => sprintf('%.2f%%', $changePercent),
				'color' => $changeColor,
				'background' => 'black',
			],
            [
                'type' => 'rectangle',
                'x' => 100,
                'y' => 185,
                'width' => 40,
                'height' => 40,
                'filled' => true,
                'color' => 'black',
            ],
		]
	];

	if ($change > 0) {
		$output['data'][] = [
			'type' => 'triangle',
			'x' => 120,
			'y' => 185,
			'x2' => 140,
			'y2' => 220,
			'x3' => 100,
			'y3' => 220,
			'filled' => true,
			'color' => 'green',
		];
	} else {
		$output['data'][] = [
			'type' => 'triangle',
			'x' => 120,
			'y' => 220,
			'x2' => 140,
			'y2' => 185,
			'x3' => 100,
			'y3' => 185,
			'filled' => true,
			'color' => 'red',
		];
	}
	return $output;
}
