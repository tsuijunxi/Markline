//
//  integration_test.dart
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import 'dart:convert';
import 'dart:io';
import 'package:integration_test/integration_test_driver.dart';

Future<void> main() => integrationDriver(
  timeout: Duration(
    minutes:
        int.tryParse(
          Platform.environment['MARKLINE_TEST_TIMEOUT_MINUTES'] ?? '3',
        ) ??
        3,
  ),
  responseDataCallback: (data) async {
    final path = Platform.environment['MARKLINE_TEST_RESULT_FILE'];
    if (path == null) {
      await writeResponseData(data);
    } else {
      await File(
        path,
      ).writeAsString(const JsonEncoder.withIndent('  ').convert(data));
    }
  },
);
