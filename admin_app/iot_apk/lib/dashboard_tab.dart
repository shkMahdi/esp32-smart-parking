import 'dart:async';
import 'package:flutter/material.dart';
import 'firebase_service.dart';

class DashboardTab extends StatefulWidget {
  const DashboardTab({super.key});

  @override
  State<DashboardTab> createState() => _DashboardTabState();
}

class _DashboardTabState extends State<DashboardTab> {
  final FirebaseService _firebaseService = FirebaseService();
  int todayEarnings = 0;
  int allTimeEarnings = 0;
  bool _isLoadingEarnings = true;

  @override
  void initState() {
    super.initState();
    _calculateEarnings();
  }

  Future<void> _calculateEarnings() async {
    setState(() => _isLoadingEarnings = true);
    try {
      final history = await _firebaseService.getHistory();
      int today = 0;
      int allTime = 0;
      final now = DateTime.now();
      final todayStart = DateTime(now.year, now.month, now.day).millisecondsSinceEpoch;

      for (var entry in history) {
        allTime += entry.totalCharged;
        if (entry.endTime >= todayStart) {
          today += entry.totalCharged;
        }
      }

      if (mounted) {
        setState(() {
          todayEarnings = today;
          allTimeEarnings = allTime;
          _isLoadingEarnings = false;
        });
      }
    } catch (e) {
      if (mounted) setState(() => _isLoadingEarnings = false);
    }
  }

  @override
  Widget build(BuildContext context) {
    return StreamBuilder<ParkingSlot>(
      stream: _firebaseService.getSlotStream(),
      builder: (context, snapshot) {
        if (snapshot.hasError) {
          return Center(child: Text("Error: ${snapshot.error}"));
        }
        if (!snapshot.hasData) {
          return const Center(child: CircularProgressIndicator(color: Color(0xFF22CC55)));
        }

        final slot = snapshot.data!;
        return RefreshIndicator(
          onRefresh: _calculateEarnings,
          child: ListView(
            padding: const EdgeInsets.all(16),
            children: [
              _buildStatusCard(slot),
              const SizedBox(height: 16),
              _buildEarningsRow(),
              const SizedBox(height: 16),
              if (slot.status == 'ACTIVE' || slot.status == 'EXPIRED') ...[
                _buildSessionInfoCard(slot),
                const SizedBox(height: 16),
              ],
              _buildDistanceCard(slot),
            ],
          ),
        );
      },
    );
  }

  Widget _buildStatusCard(ParkingSlot slot) {
    Color bgColor;
    String statusText;
    switch (slot.status) {
      case 'OCCUPIED':
        bgColor = Colors.amber.shade700;
        statusText = 'Car Detected';
        break;
      case 'ACTIVE':
        bgColor = const Color(0xFF22CC55);
        statusText = 'Booked';
        break;
      case 'EXPIRED':
        bgColor = Colors.red.shade700;
        statusText = 'Overtime!';
        break;
      default:
        bgColor = Colors.grey.shade700;
        statusText = 'Available';
    }

    final secondsAgo = (DateTime.now().millisecondsSinceEpoch - slot.lastUpdated) ~/ 1000;
    final timeStr = secondsAgo < 60 ? "$secondsAgo sec ago" : "${secondsAgo ~/ 60} min ago";

    return Container(
      width: double.infinity,
      padding: const EdgeInsets.all(24),
      decoration: BoxDecoration(
        color: const Color(0xFF1C1E28),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white10),
      ),
      child: Column(
        children: [
          const Text("Slot A1", style: TextStyle(fontSize: 18, color: Colors.white70)),
          const SizedBox(height: 12),
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 24, vertical: 8),
            decoration: BoxDecoration(
              color: bgColor,
              borderRadius: BorderRadius.circular(30),
            ),
            child: Text(
              statusText,
              style: const TextStyle(fontSize: 24, fontWeight: FontWeight.bold, color: Colors.white),
            ),
          ),
          const SizedBox(height: 12),
          Text("Last updated: $timeStr", style: const TextStyle(color: Colors.white38, fontSize: 12)),
        ],
      ),
    );
  }

  Widget _buildEarningsRow() {
    return Row(
      children: [
        Expanded(child: _buildEarningCard("Today's Earnings", todayEarnings)),
        const SizedBox(width: 16),
        Expanded(child: _buildEarningCard("All-Time Earnings", allTimeEarnings)),
      ],
    );
  }

  Widget _buildEarningCard(String label, int amount) {
    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: const Color(0xFF1C1E28),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white10),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(label, style: const TextStyle(color: Colors.white70, fontSize: 13)),
          const SizedBox(height: 8),
          _isLoadingEarnings
              ? const SizedBox(height: 20, width: 20, child: CircularProgressIndicator(strokeWidth: 2))
              : Text("\u09F3$amount", style: const TextStyle(fontSize: 20, fontWeight: FontWeight.bold, color: Color(0xFF22CC55))),
        ],
      ),
    );
  }

  Widget _buildSessionInfoCard(ParkingSlot slot) {
    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: const Color(0xFF1C1E28),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white10),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          const Text("Session Info", style: TextStyle(color: Colors.white38, fontSize: 12, fontWeight: FontWeight.bold)),
          const SizedBox(height: 12),
          _rowInfo("Minutes booked", "${slot.minutesBooked} min"),
          _rowInfo("Amount paid", "\u09F3${slot.totalPaid}"),
          if (slot.status == 'EXPIRED')
            _rowInfo("Overtime fee", "\u09F3${slot.extraCharges}", color: Colors.redAccent),
        ],
      ),
    );
  }

  Widget _rowInfo(String label, String value, {Color? color}) {
    return Padding(
      padding: const EdgeInsets.symmetric(vertical: 4),
      child: Row(
        mainAxisAlignment: MainAxisAlignment.spaceBetween,
        children: [
          Text(label, style: const TextStyle(color: Colors.white70)),
          Text(value, style: TextStyle(color: color ?? Colors.white, fontWeight: FontWeight.bold)),
        ],
      ),
    );
  }

  Widget _buildDistanceCard(ParkingSlot slot) {
    Color dotColor;
    String distText;
    if (slot.distance > 15) {
      dotColor = const Color(0xFF22CC55);
      distText = "Clear";
    } else if (slot.distance >= 10) {
      dotColor = Colors.amber;
      distText = "Warning";
    } else {
      dotColor = Colors.red;
      distText = "Car Present";
    }

    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: const Color(0xFF1C1E28),
        borderRadius: BorderRadius.circular(16),
        border: Border.all(color: Colors.white10),
      ),
      child: Row(
        mainAxisAlignment: MainAxisAlignment.spaceBetween,
        children: [
          const Text("Live Distance", style: TextStyle(color: Colors.white70)),
          Row(
            children: [
              Text("${slot.distance.toStringAsFixed(1)} cm", style: const TextStyle(fontWeight: FontWeight.bold, color: Colors.white)),
              const SizedBox(width: 8),
              Container(width: 10, height: 10, decoration: BoxDecoration(color: dotColor, shape: BoxShape.circle)),
              const SizedBox(width: 4),
              Text(distText, style: TextStyle(color: dotColor, fontSize: 12)),
            ],
          ),
        ],
      ),
    );
  }
}
