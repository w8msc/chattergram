// The operator's responsibility notice: accepted at first start (declining
// quits), and readable again from the menu. Same text as the desktop app.

import 'package:material_ui/material_ui.dart';

import 'native.dart';

/// The notice's intro, bulleted points and closing.
class NoticeText extends StatelessWidget {
  const NoticeText({super.key, required this.notice});

  final OperatorNotice notice;

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(notice.intro),
        const SizedBox(height: 12),
        for (final p in notice.points)
          Padding(
            padding: const EdgeInsets.only(bottom: 8),
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                const Text('•  '),
                Expanded(child: Text(p)),
              ],
            ),
          ),
        const SizedBox(height: 4),
        Text(notice.closing),
      ],
    );
  }
}

/// Full screen at start, before anything else.
class NoticeScreen extends StatelessWidget {
  const NoticeScreen({
    super.key,
    required this.notice,
    required this.onAccept,
    required this.onDecline,
  });

  final OperatorNotice notice;
  final VoidCallback onAccept;
  final VoidCallback onDecline;

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      body: SafeArea(
        child: Column(
          children: [
            Expanded(
              child: SingleChildScrollView(
                padding: const EdgeInsets.fromLTRB(24, 32, 24, 16),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    const Icon(Icons.cell_tower, size: 48),
                    const SizedBox(height: 16),
                    Text(
                      notice.title,
                      style: Theme.of(context).textTheme.headlineSmall,
                    ),
                    const SizedBox(height: 16),
                    NoticeText(notice: notice),
                  ],
                ),
              ),
            ),
            Padding(
              padding: const EdgeInsets.fromLTRB(24, 8, 24, 24),
              child: Row(
                mainAxisAlignment: MainAxisAlignment.end,
                children: [
                  TextButton(
                    onPressed: onDecline,
                    child: const Text('Decline'),
                  ),
                  const SizedBox(width: 12),
                  FilledButton(
                    onPressed: onAccept,
                    child: const Text('Accept'),
                  ),
                ],
              ),
            ),
          ],
        ),
      ),
    );
  }
}

/// The notice again, from the menu.
Future<void> showNotice(BuildContext context, OperatorNotice notice) {
  return showDialog<void>(
    context: context,
    builder: (context) => AlertDialog(
      title: Text(notice.title),
      content: SingleChildScrollView(child: NoticeText(notice: notice)),
      actions: [
        TextButton(
          onPressed: () => Navigator.pop(context),
          child: const Text('Close'),
        ),
      ],
    ),
  );
}
