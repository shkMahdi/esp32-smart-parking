import 'package:firebase_database/firebase_database.dart';

class ParkingSlot {
  final String status;
  final bool isPaid;
  final int totalPaid;
  final int extraCharges;
  final int minutesBooked;
  final double distance;
  final int lastUpdated;

  ParkingSlot({
    required this.status,
    required this.isPaid,
    required this.totalPaid,
    required this.extraCharges,
    required this.minutesBooked,
    required this.distance,
    required this.lastUpdated,
  });

  factory ParkingSlot.fromMap(Map<dynamic, dynamic> map) {
    return ParkingSlot(
      status: map['status'] ?? 'EMPTY',
      isPaid: map['isPaid'] ?? false,
      totalPaid: map['totalPaid'] ?? 0,
      extraCharges: map['extraCharges'] ?? 0,
      minutesBooked: map['minutesBooked'] ?? 0,
      distance: (map['distance'] ?? 0).toDouble(),
      lastUpdated: map['lastUpdated'] ?? 0,
    );
  }
}

class HistoryEntry {
  final int sessionStart;
  final int endTime;
  final int bookedMinutes;
  final int actualMinutes;
  final int overtimeMinutes;
  final int amountPaid;
  final int overtimeFee;
  final int totalCharged;

  HistoryEntry({
    required this.sessionStart,
    required this.endTime,
    required this.bookedMinutes,
    required this.actualMinutes,
    required this.overtimeMinutes,
    required this.amountPaid,
    required this.overtimeFee,
    required this.totalCharged,
  });

  factory HistoryEntry.fromMap(Map<dynamic, dynamic> map) {
    return HistoryEntry(
      sessionStart: map['sessionStart'] ?? 0,
      endTime: map['endTime'] ?? 0,
      bookedMinutes: map['bookedMinutes'] ?? 0,
      actualMinutes: map['actualMinutes'] ?? 0,
      overtimeMinutes: map['overtimeMinutes'] ?? 0,
      amountPaid: map['amountPaid'] ?? 0,
      overtimeFee: map['overtimeFee'] ?? 0,
      totalCharged: map['totalCharged'] ?? 0,
    );
  }
}

class FirebaseService {
  final FirebaseDatabase _db = FirebaseDatabase.instance;

  Stream<ParkingSlot> getSlotStream() {
    return _db.ref('parking/slot_A1').onValue.map((event) {
      final data = event.snapshot.value as Map<dynamic, dynamic>?;
      if (data == null) {
        return ParkingSlot(
          status: 'EMPTY',
          isPaid: false,
          totalPaid: 0,
          extraCharges: 0,
          minutesBooked: 0,
          distance: 0.0,
          lastUpdated: 0,
        );
      }
      return ParkingSlot.fromMap(data);
    });
  }

  Future<List<HistoryEntry>> getHistory() async {
    final snapshot = await _db.ref('parking/slot_A1_history').get();
    if (!snapshot.exists || snapshot.value == null) return [];

    final data = snapshot.value as Map<dynamic, dynamic>;
    final List<HistoryEntry> history = data.entries.map((e) {
      return HistoryEntry.fromMap(e.value as Map<dynamic, dynamic>);
    }).toList();

    // Sort by sessionStart descending (most recent first)
    history.sort((a, b) => b.sessionStart.compareTo(a.sessionStart));
    return history;
  }
}
