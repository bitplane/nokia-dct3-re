// license:BSD-3-Clause
// copyright-holders:Sandro Ronco, Gaz

#ifndef MAME_NOKIA_NOKIA_SIMI_H
#define MAME_NOKIA_NOKIA_SIMI_H

class nokia_simi_device : public device_t
{
public:
	enum class serial_fault : u8
	{
		parity_or_framing,
		work_waiting_timeout,
		unclassified_80
	};
	nokia_simi_device(const machine_config &mconfig, const char *tag, device_t *owner, u32 clock = 0);

	auto irq_cb() { return m_irq_cb.bind(); }
	auto card_detect_cb() { return m_card_detect_cb.bind(); }
	// Replaceable card peer: activation level and transmitted bytes leave
	// through callbacks so the controller owns no card topology or tag.
	auto card_activate_cb() { return m_card_activate_cb.bind(); }
	auto card_tx_cb() { return m_card_tx_cb.bind(); }

	void set_enabled(bool enabled) { m_enabled = enabled; }
	bool enabled() const { return m_enabled; }
	void set_card_present(bool present);
	bool card_present() const { return m_card_present; }
	void set_clock_enabled(int state);
	bool clock_enabled() const { return m_clock_enabled; }

	u8 control_r() const;
	void control_w(u8 data);
	void txd_w(u8 data);
	u8 rxd_r();
	u8 iir_r() const { return m_iir; }
	void iir_w(u8 data) { m_iir &= ~data; }
	u8 rx_count_r() const;
	void rx_fifo_control_w(u8 data);
	void tx_fifo_control_w(u8 data);
	u8 tx_count_r() const { return m_uart_tx_count; }

	void card_rx_w(u8 data);
	void signal_serial_fault(serial_fault fault);

protected:
	virtual void device_start() override;
	virtual void device_reset() override;

private:
	TIMER_CALLBACK_MEMBER(rx_ready);
	void clear_transfer_state();
	void schedule_card_bytes(unsigned tx_characters, bool response_added);

	devcb_write_line m_card_activate_cb;
	devcb_write8 m_card_tx_cb;
	devcb_write_line m_irq_cb;
	devcb_write_line m_card_detect_cb;
	emu_timer *m_rx_timer = nullptr;
	bool m_enabled = false;
	bool m_card_present = false;
	bool m_card_presence_initialized = false;
	bool m_clock_enabled = false;
	u8 m_control = 0;
	// Card-response serialization queue, not firmware-visible FIFO capacity.
	u8 m_rx_fifo[320] = { 0 };
	u16 m_rx_head = 0;
	u16 m_rx_tail = 0;
	u16 m_rx_count = 0;
	bool m_rx_ready = false;
	u8 m_iir = 0;
	bool m_tx_ready_pending = false;
	u8 m_uart_tx_fifo[16] = { 0 };
	u8 m_uart_tx_count = 0;
	u8 m_rx_fifo_control = 0;
	u8 m_tx_fifo_control = 0;
};

DECLARE_DEVICE_TYPE(NOKIA_SIMI, nokia_simi_device)

#endif // MAME_NOKIA_NOKIA_SIMI_H
