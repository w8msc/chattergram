// List and edit the twelve macros.

import 'package:material_ui/material_ui.dart';

import 'app_state.dart';
import 'macros.dart';
import 'settings.dart';

class MacrosScreen extends StatefulWidget {
  const MacrosScreen({super.key, required this.state, this.editIndex});

  final AppState state;

  /// Opens the editor for this macro right away.
  final int? editIndex;

  @override
  State<MacrosScreen> createState() => _MacrosScreenState();
}

class _MacrosScreenState extends State<MacrosScreen> {
  List<Macro> get macros => widget.state.settings.macros;

  @override
  void initState() {
    super.initState();
    final i = widget.editIndex;
    if (i != null) {
      WidgetsBinding.instance.addPostFrameCallback((_) => _edit(i));
    }
  }

  Future<void> _edit(int i) async {
    final result = await showModalBottomSheet<Macro>(
      context: context,
      isScrollControlled: true,
      showDragHandle: true,
      builder: (_) => _MacroEditor(index: i, macro: macros[i]),
    );
    if (result == null) return;
    setState(() => macros[i] = result);
    await widget.state.saveSettings();
  }

  Future<void> _restoreDefaults() async {
    final ok = await showDialog<bool>(
      context: context,
      builder: (context) => AlertDialog(
        title: const Text('Restore default macros?'),
        content: Text(
          'Replaces all twelve ${widget.state.settings.service.long} macros with the defaults. '
          "The other services' macros are kept.",
        ),
        actions: [
          TextButton(
            onPressed: () => Navigator.pop(context, false),
            child: const Text('Cancel'),
          ),
          FilledButton(
            onPressed: () => Navigator.pop(context, true),
            child: const Text('Restore'),
          ),
        ],
      ),
    );
    if (ok != true) return;
    final s = widget.state.settings;
    setState(
      () => s.macros = defaultMacros(ham: s.service == RadioService.ham),
    );
    await widget.state.saveSettings();
  }

  @override
  Widget build(BuildContext context) {
    return Scaffold(
      appBar: AppBar(
        title: const Text('Macros'),
        actions: [
          IconButton(
            tooltip: 'Restore defaults',
            icon: const Icon(Icons.restore),
            onPressed: _restoreDefaults,
          ),
        ],
      ),
      body: SafeArea(
        child: ListView.separated(
          itemCount: macros.length,
          separatorBuilder: (_, _) => const Divider(height: 1),
          itemBuilder: (context, i) {
            final m = macros[i];
            return ListTile(
              leading: CircleAvatar(child: Text('${i + 1}')),
              title: Text(
                m.isEmpty
                    ? 'Empty'
                    : (m.label.isEmpty ? m.text.trim() : m.label),
                style: TextStyle(
                  fontStyle: m.isEmpty ? FontStyle.italic : null,
                ),
              ),
              subtitle: m.isEmpty
                  ? const Text('Tap to program')
                  : Text(m.text, maxLines: 2, overflow: TextOverflow.ellipsis),
              onTap: () => _edit(i),
            );
          },
        ),
      ),
    );
  }
}

class _MacroEditor extends StatefulWidget {
  const _MacroEditor({required this.index, required this.macro});

  final int index;
  final Macro macro;

  @override
  State<_MacroEditor> createState() => _MacroEditorState();
}

class _MacroEditorState extends State<_MacroEditor> {
  late final _label = TextEditingController(text: widget.macro.label);
  late final _text = TextEditingController(text: widget.macro.text);

  @override
  void dispose() {
    _label.dispose();
    _text.dispose();
    super.dispose();
  }

  void _insert(String tag) {
    final sel = _text.selection;
    final at = sel.isValid ? sel.start : _text.text.length;
    final end = sel.isValid ? sel.end : at;
    final t = _text.text.replaceRange(at, end, tag);
    _text.value = TextEditingValue(
      text: t,
      selection: TextSelection.collapsed(offset: at + tag.length),
    );
  }

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: EdgeInsets.fromLTRB(
        16,
        0,
        16,
        16 + MediaQuery.viewInsetsOf(context).bottom,
      ),
      child: SingleChildScrollView(
        child: Column(
          crossAxisAlignment: CrossAxisAlignment.stretch,
          mainAxisSize: MainAxisSize.min,
          children: [
            Text(
              'Macro ${widget.index + 1}',
              style: Theme.of(context).textTheme.titleLarge,
            ),
            const SizedBox(height: 12),
            TextField(
              controller: _label,
              maxLength: 12,
              decoration: const InputDecoration(
                labelText: 'Button label',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 8),
            TextField(
              controller: _text,
              minLines: 2,
              maxLines: 5,
              decoration: const InputDecoration(
                labelText: 'Text',
                border: OutlineInputBorder(),
              ),
            ),
            const SizedBox(height: 8),
            Text(
              'Tap a tag to insert it:',
              style: Theme.of(context).textTheme.bodySmall,
            ),
            const SizedBox(height: 4),
            Wrap(
              spacing: 6,
              runSpacing: 0,
              children: [
                for (final (tag, description) in macroTags)
                  Tooltip(
                    message: description,
                    child: ActionChip(
                      label: Text(tag),
                      visualDensity: VisualDensity.compact,
                      onPressed: () => _insert(tag),
                    ),
                  ),
              ],
            ),
            const SizedBox(height: 12),
            Row(
              mainAxisAlignment: MainAxisAlignment.end,
              children: [
                TextButton(
                  onPressed: () => Navigator.pop(context, const Macro()),
                  child: const Text('Clear'),
                ),
                const SizedBox(width: 8),
                TextButton(
                  onPressed: () => Navigator.pop(context),
                  child: const Text('Cancel'),
                ),
                const SizedBox(width: 8),
                FilledButton(
                  onPressed: () => Navigator.pop(
                    context,
                    Macro(_label.text.trim(), _text.text),
                  ),
                  child: const Text('Save'),
                ),
              ],
            ),
          ],
        ),
      ),
    );
  }
}
