import 'package:flutter/material.dart';
import 'package:intl/intl.dart';
import 'firebase_service.dart';

class HistoryTab extends StatefulWidget {
  const HistoryTab({super.key});

  @override
  State<HistoryTab> createState() => _HistoryTabState();
}

class _HistoryTabState extends State<HistoryTab> {
  final FirebaseService _firebaseService = FirebaseService();
  late Future<List<HistoryEntry>> _historyFuture;

  @override
  void initState() {
    super.initState();
    _historyFuture = _firebaseService.getHistory();
  }

  Future<void> _refreshHistory() async {
    setState(() {
      _historyFuture = _firebaseService.getHistory();
    });
  }

  @override
  Widget build(BuildContext context) {
    return RefreshIndicator(
      onRefresh: _refreshHistory,
      color: const Color(0xFF22CC55),
      child: FutureBuilder<List<HistoryEntry>>(
        future: _historyFuture,
        builder: (context, snapshot) {
          if (snapshot.connectionState == ConnectionState.waiting) {
            return const Center(child: CircularProgressIndicator(color: Color(0xFF22CC55)));
          }
          if (snapshot.hasError) {
            return Center(child: Text("Error: ${snapshot.error}", style: const TextStyle(color: Colors.white70)));
          }

          final history = snapshot.data ?? [];
          if (history.isEmpty) {
            return const Center(child: Text("No sessions yet", style: TextStyle(color: Colors.white38)));
          }

          return ListView.builder(
            padding: const EdgeInsets.all(16),
            itemCount: history.length,
            itemBuilder: (context, index) {
              return _buildHistoryCard(history[index]);
            },
          );
        },
      ),
    );
  }

  Widget _buildHistoryCard(HistoryEntry entry) {
    // Check if timestamp is in seconds (10 digits) or milliseconds (13 digits)
    int timestamp = entry.sessionStart;
    if (timestamp.toString().length <= 10) {
      timestamp *= 1000; // Convert seconds to milliseconds
    }

    final date = DateTime.fromMillisecondsSinceEpoch(timestamp);
    final formattedDate = DateFormat('MMM dd, yyyy • h:mm a').format(date);

    return Container(
      margin: const EdgeInsets.only(bottom: 12),
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: const Color(0xFF1C1E28),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white10),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(formattedDate, style: const TextStyle(color: Colors.white38, fontSize: 12)),
          const SizedBox(height: 12),
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text("Duration", style: TextStyle(color: Colors.white.withOpacity(0.5), fontSize: 12)),
                  Text("${entry.bookedMinutes} min booked / ${entry.actualMinutes} min actual",
                      style: const TextStyle(color: Colors.white, fontSize: 13)),
                ],
              ),
            ],
          ),
          if (entry.overtimeMinutes > 0) ...[
            const SizedBox(height: 8),
            Text("${entry.overtimeMinutes} min overtime", style: const TextStyle(color: Colors.redAccent, fontSize: 12)),
          ],
          const Divider(color: Colors.white10, height: 24),
          Row(
            mainAxisAlignment: MainAxisAlignment.spaceBetween,
            children: [
              Text(
                "\u09F3${entry.amountPaid} paid + \u09F3${entry.overtimeFee} overtime",
                style: const TextStyle(color: Colors.white70, fontSize: 12),
              ),
              Text(
                "= \u09F3${entry.totalCharged}",
                style: const TextStyle(color: Color(0xFF22CC55), fontWeight: FontWeight.bold, fontSize: 16),
              ),
            ],
          ),
        ],
      ),
    );
  }
}
